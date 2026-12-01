/* ScummVM - Graphic Adventure Engine
 *
 * ScummVM is the legal property of its developers, whose names
 * are too numerous to list here. Please refer to the COPYRIGHT
 * file distributed with this source distribution.
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 *
 */

#include "common/algorithm.h"
#include "common/array.h"
#include "common/debug.h"
#include "common/endian.h"
#include "common/stream.h"
#include "common/textconsole.h"
#include "common/util.h"

#include "ultima/ultima.h"
#include "ultima/ultima8/misc/translation_catalog.h"

namespace Ultima {
namespace Ultima8 {

namespace {

const uint32 MO_MAGIC = 0x950412de;
const uint32 MO_MAGIC_SWAPPED = 0xde120495;
const uint32 MO_MAX_SIZE = 64 * 1024 * 1024;
const char CONTEXT_SEPARATOR = '\x04';

bool parseHex(const Common::String &s, uint16 &value) {
	if (s.empty() || s.size() > 4)
		return false;
	uint v = 0;
	for (uint i = 0; i < s.size(); i++) {
		char c = s[i];
		v <<= 4;
		if (c >= '0' && c <= '9')
			v |= c - '0';
		else if (c >= 'a' && c <= 'f')
			v |= c - 'a' + 10;
		else if (c >= 'A' && c <= 'F')
			v |= c - 'A' + 10;
		else
			return false;
	}
	value = v;
	return true;
}

//! Bytes of the UTF-8 character starting with c (1 for other bytes)
uint utf8CharLength(uint8 c) {
	if (c >= 0xC2 && c <= 0xDF)
		return 2;
	if (c >= 0xE0 && c <= 0xEF)
		return 3;
	if (c >= 0xF0 && c <= 0xF4)
		return 4;
	return 1;
}

bool hasTextAt(const Common::String &text, uint pos, const Common::String &part) {
	return text.size() - pos >= part.size() && !strncmp(text.c_str() + pos, part.c_str(), part.size());
}

} // End of anonymous namespace

TranslationCatalog::TranslationCatalog() : _skipped(0), _termCount(0) {
}

void TranslationCatalog::clear() {
	_entries.clear();
	_templates.clear();
	_barkContexts.clear();
	_terms.clear();
	_termCount = 0;
	_skipped = 0;
	_language.clear();
}

Common::String TranslationCatalog::barkContext(uint16 classId, uint16 ip) {
	return Common::String::format("bark %04X:%04X", classId, ip);
}

Common::String TranslationCatalog::callSiteContext(const char *kind, uint16 classId, uint16 ip) {
	return Common::String::format("%s %04X:%04X", kind, classId, ip);
}

Common::String TranslationCatalog::askContext(uint16 classId) {
	return Common::String::format("ask %04X", classId);
}

Common::String TranslationCatalog::movieContext(const Common::String &movieId, int frameNo) {
	Common::String upper = movieId;
	upper.toUppercase();
	return Common::String::format("movie %s:%d", upper.c_str(), frameNo);
}

static bool isNumPlaceholder(const Common::String &name) {
	if (name == "num")
		return true;
	if (!name.hasPrefix("num") || name.size() < 4 || name.size() > 5 || name[3] == '0')
		return false;
	for (uint i = 3; i < name.size(); i++) {
		if (!Common::isDigit(name[i]))
			return false;
	}
	return true;
}

Common::String TranslationCatalog::canonicalParam(const Common::String &name) {
	uint16 value = 0;
	if (name.hasPrefix("var") && name.size() <= 5 && parseHex(name.substr(3), value) && value <= 0xFF)
		return Common::String::format("var%02X", value);
	if (name.hasPrefix("call_") && parseHex(name.substr(5), value))
		return Common::String::format("call_%04X", value);
	// partN: a piece of a sentence combined from pieces (N = 1..99)
	if (name.hasPrefix("part") && name.size() >= 5 && name.size() <= 6 && name[4] != '0' &&
	        Common::isDigit(name[4]) && (name.size() == 5 || Common::isDigit(name[5])))
		return name;
	return Common::String();
}

bool TranslationCatalog::canonicalContext(const Common::String &context, Common::String &canonical) {
	uint16 classId = 0, ip = 0;
	if (context == "ui" || context == "term" ||
	        context == "computer" || context == "datalink" || context == "weapon") {
		canonical = context;
		return true;
	}
	if (context.hasPrefix("movie ")) {
		Common::String id = context.substr(6);
		size_t colon = id.findFirstOf(':');
		if (colon == Common::String::npos || colon == 0 || colon + 1 >= id.size())
			return false;
		Common::String flic = id.substr(0, colon);
		Common::String frame = id.substr(colon + 1);
		for (uint i = 0; i < flic.size(); i++) {
			char c = flic[i];
			if (!Common::isAlnum(c) && c != '_' && c != '-')
				return false;
		}
		for (uint i = 0; i < frame.size(); i++) {
			if (!Common::isDigit(frame[i]))
				return false;
		}
		canonical = movieContext(flic, atoi(frame.c_str()));
		return true;
	}
	static const char *const callSiteKinds[] = { "bark", "book", "scroll", "grave", "plaque" };
	for (const char *kind : callSiteKinds) {
		Common::String prefix = Common::String(kind) + " ";
		if (!context.hasPrefix(prefix.c_str()))
			continue;
		Common::String id = context.substr(prefix.size());
		// "#frame": an entry for one frame of the item (barks only)
		Common::String frame;
		size_t hash = id.findFirstOf('#');
		if (hash != Common::String::npos) {
			frame = id.substr(hash + 1);
			id = id.substr(0, hash);
			if (strcmp(kind, "bark") || frame.empty() || frame.size() > 3)
				return false;
			for (uint i = 0; i < frame.size(); i++) {
				if (!Common::isDigit(frame[i]))
					return false;
			}
			frame = Common::String::format("#%d", atoi(frame.c_str()));
		}
		size_t colon = id.findFirstOf(':');
		if (colon == Common::String::npos ||
		        !parseHex(id.substr(0, colon), classId) ||
		        !parseHex(id.substr(colon + 1), ip))
			return false;
		canonical = callSiteContext(kind, classId, ip) + frame;
		return true;
	}
	if (context.hasPrefix("ask ")) {
		if (!parseHex(context.substr(4), classId))
			return false;
		canonical = askContext(classId);
		return true;
	}
	if (context.hasPrefix("param ")) {
		Common::String id = context.substr(6);
		size_t colon = id.findFirstOf(':');
		if (colon == Common::String::npos || !parseHex(id.substr(0, colon), classId))
			return false;
		Common::String param = canonicalParam(id.substr(colon + 1));
		if (param.empty())
			return false;
		canonical = Common::String::format("param %04X:%s", classId, param.c_str());
		return true;
	}
	return false;
}

bool TranslationCatalog::placeholders(const Common::String &text, Common::Array<Common::String> &names) {
	names.clear();
	size_t pos = 0;
	while ((pos = text.findFirstOf("{}", pos)) != Common::String::npos) {
		if (text[pos] == '}')
			return false;
		size_t end = text.findFirstOf('}', pos);
		if (end == Common::String::npos)
			return false;
		Common::String name = text.substr(pos + 1, end - pos - 1);
		if (name != "name" && !isNumPlaceholder(name) && canonicalParam(name) != name)
			return false;
		names.push_back(name);
		pos = end + 1;
	}
	return true;
}

namespace {

// A template split into literal text and placeholders
struct TemplatePart {
	bool _placeholder;
	Common::String _text;
};

void splitTemplate(const Common::String &tmpl, Common::Array<TemplatePart> &parts) {
	size_t pos = 0;
	while (pos < tmpl.size()) {
		size_t open = tmpl.findFirstOf('{', pos);
		if (open == Common::String::npos)
			open = tmpl.size();
		if (open > pos) {
			TemplatePart literal = { false, tmpl.substr(pos, open - pos) };
			parts.push_back(literal);
		}
		if (open == tmpl.size())
			break;
		size_t close = tmpl.findFirstOf('}', open);
		TemplatePart placeholder = { true, tmpl.substr(open + 1, close - open - 1) };
		parts.push_back(placeholder);
		pos = close + 1;
	}
}

bool matchParts(const Common::Array<TemplatePart> &parts, uint index, const Common::String &text,
                uint pos, Common::Array<Common::String> &values) {
	if (index == parts.size())
		return pos == text.size();

	const TemplatePart &part = parts[index];
	if (!part._placeholder) {
		if (text.size() - pos < part._text.size() ||
		        strncmp(text.c_str() + pos, part._text.c_str(), part._text.size()) != 0)
			return false;
		return matchParts(parts, index + 1, text, pos + part._text.size(), values);
	}

	// A placeholder matches at least one character; try the shortest first
	for (uint end = pos + 1; end <= text.size(); end++) {
		values.push_back(text.substr(pos, end - pos));
		if (matchParts(parts, index + 1, text, end, values))
			return true;
		values.pop_back();
	}
	return false;
}

} // End of anonymous namespace

bool TranslationCatalog::matchTemplate(const Common::String &tmpl, const Common::String &text,
                                       Common::Array<Common::String> &values) {
	Common::Array<Common::String> names;
	if (!placeholders(tmpl, names))
		return false;
	Common::Array<TemplatePart> parts;
	splitTemplate(tmpl, parts);
	values.clear();
	return matchParts(parts, 0, text, 0, values);
}

Common::String TranslationCatalog::fillTemplate(const Common::String &tmpl,
		const Common::Array<Common::String> &names, const Common::Array<Common::String> &values) {
	Common::Array<TemplatePart> parts;
	splitTemplate(tmpl, parts);
	Common::String out;
	for (const auto &part : parts) {
		if (!part._placeholder) {
			out += part._text;
			continue;
		}
		for (uint i = 0; i < names.size() && i < values.size(); i++) {
			if (names[i] == part._text) {
				out += values[i];
				break;
			}
		}
	}
	return out;
}

// Same rules as the UTF-8 font decoding: anything it would draw with the
// legacy 8-bit fallback is rejected here.
bool TranslationCatalog::isValidUTF8(const Common::String &text) {
	uint i = 0;
	while (i < text.size()) {
		uint8 c = text[i];
		uint n;
		if (c < 0x80)
			n = 1;
		else if (c >= 0xC2 && c <= 0xDF)
			n = 2;
		else if (c >= 0xE0 && c <= 0xEF)
			n = 3;
		else if (c >= 0xF0 && c <= 0xF4)
			n = 4;
		else
			return false;
		if (n > text.size() - i)
			return false;
		for (uint k = 1; k < n; k++) {
			if ((static_cast<uint8>(text[i + k]) & 0xC0) != 0x80)
				return false;
		}
		i += n;
	}
	return true;
}

uint TranslationCatalog::readingLength(const Common::String &text, uint start, uint end) {
	if (end > text.size())
		end = text.size();
	uint length = 0;
	uint i = start;
	while (i < end) {
		uint8 c = text[i];
		uint n = 1;
		uint32 cp = c;
		if (c >= 0xC2 && c <= 0xF4) {
			n = c <= 0xDF ? 2 : (c <= 0xEF ? 3 : 4);
			cp = c & (0x7F >> n);
			for (uint k = 1; k < n; k++) {
				uint8 cc = i + k < end ? static_cast<uint8>(text[i + k]) : 0;
				if ((cc & 0xC0) != 0x80) {
					n = 0;
					break;
				}
				cp = (cp << 6) | (cc & 0x3F);
			}
			if (!n) {
				// not UTF-8: a byte of the game's code page
				n = 1;
				cp = c;
			}
		}
		// CJK characters and full-width forms: one takes about as long to
		// read as three English letters (and translates about three)
		length += (cp >= 0x2E80 && cp <= 0xD7FF) || (cp >= 0xF900 && cp <= 0xFFEF) ||
		          (cp >= 0x20000 && cp <= 0x3FFFF) ? CJK_READING_WEIGHT : 1;
		i += n;
	}
	return length;
}

void TranslationCatalog::addTerm(const Common::String &text, const Common::String &english) {
	Common::String first = text.substr(0, utf8CharLength(text[0]));
	Common::Array<Term> &list = _terms[first];
	for (const Term &t : list) {
		if (t._text == text)
			return;     // the same name twice: the first one counts
	}
	// longest first, so that a longer name wins over a name inside it
	uint pos = 0;
	while (pos < list.size() && list[pos]._text.size() >= text.size())
		pos++;
	Term term;
	term._text = text;
	term._english = english;
	list.insert_at(pos, term);
	_termCount++;
}

Common::String TranslationCatalog::annotateTerms(const Common::String &text,
		Common::HashMap<Common::String, bool> &shown) const {
	if (_terms.empty())
		return text;

	Common::String out;
	uint i = 0;
	while (i < text.size()) {
		uint n = MIN<uint>(utf8CharLength(text[i]), text.size() - i);
		const Term *found = nullptr;
		TermMap::const_iterator it = _terms.find(text.substr(i, n));
		if (it != _terms.end()) {
			for (const Term &t : it->_value) {
				if (hasTextAt(text, i, t._text)) {
					found = &t;
					break;
				}
			}
		}
		if (!found) {
			out += text.substr(i, n);
			i += n;
			continue;
		}

		out += found->_text;
		i += found->_text.size();
		if (found->_english.empty() || shown.contains(found->_text))
			continue;
		shown[found->_text] = true;
		// the translator may have written the English already
		Common::String paren = "(" + found->_english + ")";
		Common::String fullWidthParen = "\xEF\xBC\x88" + found->_english + "\xEF\xBC\x89";
		if (!hasTextAt(text, i, paren) && !hasTextAt(text, i, fullWidthParen))
			out += paren;
	}
	return out;
}

void TranslationCatalog::listEntries(Common::Array<Entry> &entries) const {
	entries.clear();
	for (EntryMap::const_iterator it = _entries.begin(); it != _entries.end(); ++it) {
		size_t sep = it->_key.findFirstOf(CONTEXT_SEPARATOR);
		Entry e;
		e._context = it->_key.substr(0, sep);
		e._source = it->_key.substr(sep + 1);
		e._translation = it->_value;
		entries.push_back(e);
	}
}

void TranslationCatalog::parseHeader(const Common::String &header) {
	size_t start = 0;
	while (start < header.size()) {
		size_t end = header.findFirstOf('\n', start);
		if (end == Common::String::npos)
			end = header.size();
		Common::String line = header.substr(start, end - start);
		if (line.hasPrefixIgnoreCase("Language:")) {
			_language = line.substr(9);
			_language.trim();
		}
		start = end + 1;
	}
}

void TranslationCatalog::addEntry(const Common::String &key, const Common::String &translation,
                                  const Common::String &name) {
	size_t sep = key.findFirstOf(CONTEXT_SEPARATOR);
	if (sep == Common::String::npos) {
		warning("[U8-L10N] %s: entry without context skipped: \"%s\"", name.c_str(), key.c_str());
		_skipped++;
		return;
	}

	Common::String context;
	if (!canonicalContext(key.substr(0, sep), context)) {
		warning("[U8-L10N] %s: unknown context skipped: \"%s\"", name.c_str(),
		        key.substr(0, sep).c_str());
		_skipped++;
		return;
	}

	Common::String source = key.substr(sep + 1);
	if (source.empty() || translation.empty() ||
	        source.contains('\0') || translation.contains('\0')) {
		// empty text, or a plural entry (forms are NUL separated)
		warning("[U8-L10N] %s: %s: empty or plural entry skipped", name.c_str(), context.c_str());
		_skipped++;
		return;
	}

	if (!isValidUTF8(translation)) {
		warning("[U8-L10N] %s: %s: translation is not valid UTF-8, skipped", name.c_str(),
		        context.c_str());
		_skipped++;
		return;
	}

	if (context == "term") {
		// a name in the translations (UTF-8) and the English shown with it
		if (!isValidUTF8(source)) {
			warning("[U8-L10N] %s: term is not valid UTF-8, skipped", name.c_str());
			_skipped++;
			return;
		}
		addTerm(source, translation == "-" ? Common::String() : translation);
		return;
	}

	Common::String fullKey = context;
	fullKey += CONTEXT_SEPARATOR;
	fullKey += source;
	if (_entries.contains(fullKey)) {
		warning("[U8-L10N] %s: %s: duplicate entry skipped: \"%s\"", name.c_str(),
		        context.c_str(), source.c_str());
		_skipped++;
		return;
	}

	// A sentence template (a line, answer, computer message, datalink or UI label):
	// the translation must use the same placeholders
	Common::Array<Common::String> sourceNames, translationNames;
	bool isTemplate = (context.hasPrefix("bark ") || context.hasPrefix("ask ") ||
	                   context == "computer" || context == "datalink" || context == "ui") &&
	                  source.contains('{');
	if (isTemplate) {
		bool ok = placeholders(source, sourceNames) && placeholders(translation, translationNames);
		for (uint i = 0; ok && i < sourceNames.size(); i++)
			ok = Common::find(translationNames.begin(), translationNames.end(), sourceNames[i]) != translationNames.end();
		for (uint i = 0; ok && i < translationNames.size(); i++)
			ok = Common::find(sourceNames.begin(), sourceNames.end(), translationNames[i]) != sourceNames.end();
		if (!ok) {
			warning("[U8-L10N] %s: %s: placeholders of translation and source differ, skipped",
			        name.c_str(), context.c_str());
			_skipped++;
			return;
		}
	}

	_entries[fullKey] = translation;
	if (isTemplate) {
		Template t;
		t._source = source;
		t._translation = translation;
		t._literalLength = source.size();
		for (uint i = 0; i < sourceNames.size(); i++)
			t._literalLength -= sourceNames[i].size() + 2;
		_templates[context].push_back(t);
	}
	// Shared text-keyed contexts (answers, params, ui, Crusader computer/datalink/weapon)
	// return kMiss rather than kSourceMismatch when an entry is absent.
	if (!context.hasPrefix("ask ") && !context.hasPrefix("param ") &&
	        context != "ui" && context != "computer" &&
	        context != "datalink" && context != "weapon")
		_barkContexts[context] = true;
}

bool TranslationCatalog::load(Common::SeekableReadStream &rs, const Common::String &name) {
	clear();

	int64 size = rs.size();
	if (size < 28 || size > MO_MAX_SIZE) {
		warning("[U8-L10N] %s: not a translation catalog (size %d)", name.c_str(), (int)size);
		return false;
	}

	Common::Array<byte> data;
	data.resize(size);
	rs.seek(0);
	if (rs.read(data.data(), size) != (uint32)size) {
		warning("[U8-L10N] %s: read error", name.c_str());
		return false;
	}

	uint32 magic = READ_LE_UINT32(data.data());
	bool bigEndian;
	if (magic == MO_MAGIC)
		bigEndian = false;
	else if (magic == MO_MAGIC_SWAPPED)
		bigEndian = true;
	else {
		warning("[U8-L10N] %s: not a gettext MO file", name.c_str());
		return false;
	}

	auto read32 = [&](uint32 offset) -> uint32 {
		const byte *p = data.data() + offset;
		return bigEndian ? READ_BE_UINT32(p) : READ_LE_UINT32(p);
	};

	uint32 revision = read32(4);
	uint32 count = read32(8);
	uint32 origTable = read32(12);
	uint32 transTable = read32(16);
	if ((revision >> 16) > 1) {
		warning("[U8-L10N] %s: unsupported MO revision %x", name.c_str(), revision);
		return false;
	}
	// Each table has count (length, offset) pairs of 8 bytes
	if (count > (uint32)size / 16 ||
	        origTable > (uint32)size || (uint32)size - origTable < count * 8 ||
	        transTable > (uint32)size || (uint32)size - transTable < count * 8) {
		warning("[U8-L10N] %s: corrupt string tables", name.c_str());
		return false;
	}

	// Validate every string before using any of them
	auto stringOk = [&](uint32 table, uint32 index) -> bool {
		uint32 len = read32(table + index * 8);
		uint32 off = read32(table + index * 8 + 4);
		return off <= (uint32)size && len < (uint32)size - off;  // room for the NUL
	};
	auto getString = [&](uint32 table, uint32 index) -> Common::String {
		uint32 len = read32(table + index * 8);
		uint32 off = read32(table + index * 8 + 4);
		return Common::String(reinterpret_cast<const char *>(data.data()) + off, len);
	};

	for (uint32 i = 0; i < count; i++) {
		if (!stringOk(origTable, i) || !stringOk(transTable, i)) {
			warning("[U8-L10N] %s: string %u is out of bounds", name.c_str(), i);
			return false;
		}
	}

	for (uint32 i = 0; i < count; i++) {
		Common::String key = getString(origTable, i);
		Common::String translation = getString(transTable, i);
		if (key.empty())
			parseHeader(translation);
		else
			addEntry(key, translation, name);
	}

	debugC(1, kDebugLocalization, "[U8-L10N] %s: %u entries loaded, %u skipped, language \"%s\"",
	       name.c_str(), _entries.size(), _skipped, _language.c_str());
	return true;
}

bool TranslationCatalog::findContext(const Common::String &context, Common::String &source,
                                     Common::String &translation) const {
	Common::String canonical;
	if (!canonicalContext(context, canonical))
		return false;
	canonical += CONTEXT_SEPARATOR;
	for (const auto &e : _entries) {
		if (e._key.hasPrefix(canonical)) {
			source = e._key.substr(canonical.size());
			translation = e._value;
			return true;
		}
	}
	return false;
}

bool TranslationCatalog::lookupTemplate(const Common::String &context, const Common::String &source,
                                        Common::String &translation) const {
	TemplateMap::const_iterator t = _templates.find(context);
	if (t == _templates.end())
		return false;

	// Parameters belong to the class ("bark CCCC:IIII", "ask CCCC")
	size_t space = context.findFirstOf(' ');
	Common::String paramPrefix = space != Common::String::npos
	                             ? ("param " + context.substr(space + 1, 4) + ":")
	                             : Common::String();

	// If several templates match, the one with the most fixed text is the
	// most specific ("{part1}of {part2}" vs "{part1}of {part2}with {num} uses")
	const Template *best = nullptr;
	Common::Array<Common::String> bestValues;
	for (const Template &tmpl : t->_value) {
		Common::Array<Common::String> values;
		if ((!best || tmpl._literalLength > best->_literalLength) &&
		        matchTemplate(tmpl._source, source, values)) {
			best = &tmpl;
			bestValues = values;
		}
	}
	if (!best)
		return false;

	Common::Array<Common::String> names;
	placeholders(best->_source, names);
	for (uint i = 0; i < names.size(); i++) {
		if (names[i] == "name" || isNumPlaceholder(names[i]) || paramPrefix.empty())
			continue;
		Common::String key = paramPrefix + names[i];
		key += CONTEXT_SEPARATOR;
		key += bestValues[i];
		EntryMap::const_iterator p = _entries.find(key);
		if (p != _entries.end())
			bestValues[i] = p->_value;
	}
	translation = fillTemplate(best->_translation, names, bestValues);
	return true;
}

TranslationCatalog::Result TranslationCatalog::lookup(const Common::String &context,
		const Common::String &source, Common::String &translation) const {
	Common::String key = context;
	key += CONTEXT_SEPARATOR;
	key += source;
	EntryMap::const_iterator it = _entries.find(key);
	if (it != _entries.end()) {
		translation = it->_value;
		return kHit;
	}
	if (lookupTemplate(context, source, translation))
		return kHit;
	return _barkContexts.contains(context) ? kSourceMismatch : kMiss;
}

} // End of namespace Ultima8
} // End of namespace Ultima
