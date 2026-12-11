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

#include "common/config-manager.h"
#include "common/events.h"
#include "ultima/ultima8/world/actors/cru_avatar_mover_process.h"

#include "ultima/ultima8/world/actors/main_actor.h"
#include "ultima/ultima8/kernel/kernel.h"
#include "ultima/ultima8/world/actors/actor_anim_process.h"
#include "ultima/ultima8/world/get_object.h"
#include "ultima/ultima8/world/current_map.h"
#include "ultima/ultima8/world/world.h"
#include "ultima/ultima8/misc/direction_util.h"
#include "ultima/ultima8/audio/audio_process.h"
#include "ultima/ultima8/gumps/game_map_gump.h"
#include "ultima/ultima8/gumps/modal_gump.h"
#include "ultima/ultima8/kernel/mouse.h"
#include "ultima/ultima8/games/game_data.h"
#include "ultima/ultima8/gfx/anim_dat.h"
#include "ultima/ultima8/gfx/main_shape_archive.h"
#include "ultima/ultima8/gfx/shape.h"
#include "ultima/ultima8/gfx/shape_frame.h"
#include "ultima/ultima8/world/actors/anim_action.h"
#include "ultima/ultima8/world/camera_process.h"

namespace Ultima {
namespace Ultima8 {

DEFINE_RUNTIME_CLASSTYPE_CODE(CruAvatarMoverProcess)

static const int REBEL_BASE_MAP = 40;

CruAvatarMoverProcess::CruAvatarMoverProcess() : AvatarMoverProcess(),
_avatarAngle(-1), _SGA1Loaded(false), _nextFireTick(0), _lastNPCAlertTick(0),
_pendingFire(false), _pendingFireExpireTick(0), _lastDesiredMoveDir(dir_current),
_joyMoveX(0), _joyMoveY(0), _joyAimX(0), _joyAimY(0), _usingJoyAim(false), _runLocked(false) {
}


CruAvatarMoverProcess::~CruAvatarMoverProcess() {
}

static bool _isAnimRunningWalking(Animation::Sequence anim) {
	return (anim == Animation::run || anim == Animation::combatRunSmallWeapon ||
			anim == Animation::walk);
}

static bool _isModernInterruptible(Animation::Sequence anim) {
	return (anim == Animation::walk ||
			anim == Animation::run ||
			anim == Animation::startRun ||
			anim == Animation::startRunSmallWeapon ||
			anim == Animation::combatRunSmallWeapon ||
			anim == Animation::stopRunningAndDrawSmallWeapon ||
			anim == Animation::readyWeapon ||
			anim == Animation::unreadyWeapon ||
			anim == Animation::combatStand ||
			anim == Animation::stand ||
			anim == Animation::kneel ||
			anim == Animation::advance ||
			anim == Animation::retreat);
}

void CruAvatarMoverProcess::run() {

	// Even when we are not doing anything (because we're waiting for an anim)
	// we check if the combat angle needs updating - this keeps it smooth.

	const Actor *avatar = getControlledActor();

	// Controlled actor may have gone
	if (!avatar)
		return;

	if (Ultima8Engine::get_instance()->isModernControls()) {
		Kernel *kernel = Kernel::get_instance();
		const uint32 nowTick = kernel->getTickNum();
		const bool stasis = Ultima8Engine::get_instance()->isAvatarInStasis();
		Gump *desktop = Ultima8Engine::get_instance()->getDesktopGump();
		const bool hasModal = desktop && desktop->FindGump<ModalGump>();

		if (stasis || hasModal || nowTick > _pendingFireExpireTick) {
			_pendingFire = false;
		}

		const bool wantsFire = (hasMovementFlags(MOVE_ATTACKING) || _pendingFire) &&
							   avatar->getMapNum() != REBEL_BASE_MAP;
		const bool wantsAim = (hasMovementFlags(MOVE_MODERN_AIM) || isJoyAimActive()) &&
							  avatar->getMapNum() != REBEL_BASE_MAP;

		if (avatar->getMapNum() != REBEL_BASE_MAP &&
			((avatar->isInCombat() && avatar->getLastAnim() != Animation::run) ||
			 wantsFire || wantsAim)) {
			int32 aimCd = 0;
			Direction aimDir = dir_north;
			if (computeMouseAim(aimCd, aimDir)) {
				_avatarAngle = aimCd;
			} else if (_avatarAngle < 0) {
				_avatarAngle = Direction_ToCentidegrees(avatar->getDir());
			}
		} else {
			_avatarAngle = -1;
		}

		// Interruptible locomotion & idle animations: never block firing, dodging,
		// aiming, direction reversals, or crisp stops in modern controls.
		if (!stasis && !hasModal && avatar->isBusy() && !avatar->getGravityPID()) {
			const Animation::Sequence lastanim = avatar->getLastAnim();
			if (_isModernInterruptible(lastanim)) {
				bool shouldInterrupt = false;

				if (wantsFire && nowTick >= _nextFireTick) {
					shouldInterrupt = true;
				} else if (hasMovementFlags(MOVE_MODERN_DODGE)) {
					shouldInterrupt = true;
				} else if (wantsAim && !avatar->isInCombat()) {
					shouldInterrupt = true;
				} else if (lastanim == Animation::walk || lastanim == Animation::run ||
						   lastanim == Animation::startRun || lastanim == Animation::startRunSmallWeapon ||
						   lastanim == Animation::combatRunSmallWeapon ||
						   lastanim == Animation::advance || lastanim == Animation::retreat) {
					int x, y;
					getModernMoveAxes(x, y);
					if (x == 0 && y == 0) {
						// Crisp stop when movement keys are released
						_lastDesiredMoveDir = dir_current;
						shouldInterrupt = true;
					} else if (!wantsAim && !wantsFire) {
						Direction desiredDir = Direction_Get(y, x, dirmode_8dirs);
						if (desiredDir != _lastDesiredMoveDir) {
							_lastDesiredMoveDir = desiredDir;
							shouldInterrupt = true;
						} else if (lastanim == Animation::walk && isRunActive()) {
							shouldInterrupt = true;
						} else if ((lastanim == Animation::run || lastanim == Animation::startRun ||
								    lastanim == Animation::combatRunSmallWeapon) && !isRunActive()) {
							shouldInterrupt = true;
						}
					}
				} else if (lastanim == Animation::stopRunningAndDrawSmallWeapon ||
						   lastanim == Animation::readyWeapon ||
						   lastanim == Animation::unreadyWeapon) {
					int x, y;
					getModernMoveAxes(x, y);
					if (x != 0 || y != 0 || wantsAim || wantsFire)
						shouldInterrupt = true;
				}

				if (shouldInterrupt) {
					kernel->killProcesses(avatar->getObjId(), ActorAnimProcess::ACTOR_ANIM_PROC_TYPE, true);
				}
			}
		}

		clearMovementFlag(MOVE_PENDING_TURN_LEFT | MOVE_PENDING_TURN_RIGHT);
		AvatarMoverProcess::run();
		return;
	}

	// When in combat and not running, update the angle.
	// Otherwise, angle is kept as -1 and direction is just actor dir.
	if (avatar->isInCombat() && (avatar->getLastAnim() != Animation::run)) {
		if (_avatarAngle < 0) {
			_avatarAngle = Direction_ToCentidegrees(avatar->getDir());
		}
		if (!hasMovementFlags(MOVE_FORWARD | MOVE_JUMP | MOVE_STEP)) {
			// See comment on _avatarAngle in header about these constants
			if (hasMovementFlags(MOVE_TURN_LEFT)) {
				if (isRunActive())
					_avatarAngle -= 375;
				else
					_avatarAngle -= 150;

				if (_avatarAngle < 0)
					_avatarAngle += 36000;
			}
			if (hasMovementFlags(MOVE_TURN_RIGHT)) {
				if (isRunActive())
					_avatarAngle += 375;
				else
					_avatarAngle += 150;

				_avatarAngle = _avatarAngle % 36000;
			}
		}
	} else {
		_avatarAngle = -1;
		// Check for a turn request while running or walking.  This only happens
		// once per arrow keydown, so clear the flag.
		if (_isAnimRunningWalking(avatar->getLastAnim())
			&& hasMovementFlags(MOVE_FORWARD)
			&& (hasMovementFlags(MOVE_TURN_LEFT) || hasMovementFlags(MOVE_TURN_RIGHT) ||
				hasMovementFlags(MOVE_PENDING_TURN_LEFT) || hasMovementFlags(MOVE_PENDING_TURN_RIGHT))) {
			Kernel *kernel = Kernel::get_instance();
			// Stop the current animation and turn now.
			kernel->killProcesses(avatar->getObjId(), ActorAnimProcess::ACTOR_ANIM_PROC_TYPE, true);

			Direction curdir = avatar->getDir();
			Animation::Sequence anim = isRunActive() ? Animation::run : Animation::walk;
			DirectionMode dirmode = avatar->animDirMode(anim);
			Direction dir = getTurnDirForTurnFlags(curdir, dirmode);
			clearMovementFlag(MOVE_TURN_LEFT | MOVE_TURN_RIGHT |
							  MOVE_PENDING_TURN_LEFT | MOVE_PENDING_TURN_RIGHT);
			step(anim, dir);
			return;
		}
	}

	// Pending turns shouldn't stick around.
	clearMovementFlag(MOVE_PENDING_TURN_LEFT | MOVE_PENDING_TURN_RIGHT);

	// Now do the regular process
	AvatarMoverProcess::run();
}

void CruAvatarMoverProcess::clearMovementFlag(uint32 mask) {
	// Set a pending turn if we haven't already cleared the turn
	if ((mask & MOVE_TURN_LEFT) && hasMovementFlags(MOVE_TURN_LEFT))
		setMovementFlag(MOVE_PENDING_TURN_LEFT);
	else if ((mask & MOVE_TURN_RIGHT) && hasMovementFlags(MOVE_TURN_RIGHT))
		setMovementFlag(MOVE_PENDING_TURN_RIGHT);

	AvatarMoverProcess::clearMovementFlag(mask);
}

void CruAvatarMoverProcess::resetMovementFlags() {
	AvatarMoverProcess::resetMovementFlags();
	_joyMoveX = 0;
	_joyMoveY = 0;
	_joyAimX = 0;
	_joyAimY = 0;
	_pendingFire = false;
}

bool CruAvatarMoverProcess::onActionDown(KeybindingAction action) {
	if (action == ACTION_TOGGLE_RUN) {
		_runLocked = !_runLocked;
		return true;
	}
	bool handled = AvatarMoverProcess::onActionDown(action);
	if (handled && action == ACTION_ATTACK && Ultima8Engine::get_instance()->isModernControls()) {
		_pendingFire = true;
		_pendingFireExpireTick = Kernel::get_instance()->getTickNum() + 18;
	}
	return handled;
}

bool CruAvatarMoverProcess::onActionUp(KeybindingAction action) {
	if (action == ACTION_TOGGLE_RUN) {
		return true;
	}
	return AvatarMoverProcess::onActionUp(action);
}

void CruAvatarMoverProcess::onMouseDown(int button, int32 mx, int32 my) {
	AvatarMoverProcess::onMouseDown(button, mx, my);

	if (Ultima8Engine::get_instance()->isModernControls()) {
		_usingJoyAim = false;
		if (button == Mouse::BUTTON_LEFT) {
			setMovementFlag(MOVE_ATTACKING);
			_pendingFire = true;
			_pendingFireExpireTick = Kernel::get_instance()->getTickNum() + 18;
		} else if (button == Mouse::BUTTON_RIGHT) {
			setMovementFlag(MOVE_MODERN_AIM);
		}
	}
}

void CruAvatarMoverProcess::onMouseUp(int button) {
	AvatarMoverProcess::onMouseUp(button);

	if (Ultima8Engine::get_instance()->isModernControls()) {
		if (button == Mouse::BUTTON_LEFT) {
			clearMovementFlag(MOVE_ATTACKING);
		} else if (button == Mouse::BUTTON_RIGHT) {
			clearMovementFlag(MOVE_MODERN_AIM);
		}
	}
}

void CruAvatarMoverProcess::onMouseMove() {
	_usingJoyAim = false;
}

int32 CruAvatarMoverProcess::getJoyDeadzone() const {
	// Respect ScummVM's global "joystick_deadzone" setting (default 3, range 0..10),
	// with a minimum 25% circular deadzone (8000 / 32767) to eliminate stick drift & rebound.
	int cfg = ConfMan.hasKey("joystick_deadzone") ? ConfMan.getInt("joystick_deadzone") : 3;
	return CLIP<int32>(MAX<int32>(8000, cfg * 2500), 8000, 26000);
}

void CruAvatarMoverProcess::onJoyAxis(int axis, int16 position) {
	switch (axis) {
	case 100: // ANALOG_MOVE_UP (JOY_LEFT_STICK_Y-)
		if (position == 0 && _joyMoveY > 0)
			return;
		_joyMoveY = -position;
		break;
	case 101: // ANALOG_MOVE_DOWN (JOY_LEFT_STICK_Y+)
		if (position == 0 && _joyMoveY < 0)
			return;
		_joyMoveY = position;
		break;
	case 102: // ANALOG_MOVE_LEFT (JOY_LEFT_STICK_X-)
		if (position == 0 && _joyMoveX > 0)
			return;
		_joyMoveX = -position;
		break;
	case 103: // ANALOG_MOVE_RIGHT (JOY_LEFT_STICK_X+)
		if (position == 0 && _joyMoveX < 0)
			return;
		_joyMoveX = position;
		break;
	case Common::JOYSTICK_AXIS_RIGHT_STICK_X:
		_joyAimX = position;
		if (isJoyAimActive())
			_usingJoyAim = true;
		break;
	case Common::JOYSTICK_AXIS_RIGHT_STICK_Y:
		_joyAimY = position;
		if (isJoyAimActive())
			_usingJoyAim = true;
		break;
	default:
		break;
	}
}

bool CruAvatarMoverProcess::isJoyAimActive() const {
	int64 dz = getJoyDeadzone();
	int64 magSq = static_cast<int64>(_joyAimX) * _joyAimX + static_cast<int64>(_joyAimY) * _joyAimY;
	return magSq >= dz * dz;
}

void CruAvatarMoverProcess::getModernMoveAxes(int &x, int &y) {
	getMovementFlagAxes(x, y);
	if (x == 0 && y == 0) {
		int64 dz = getJoyDeadzone();
		int64 magSq = static_cast<int64>(_joyMoveX) * _joyMoveX + static_cast<int64>(_joyMoveY) * _joyMoveY;
		if (magSq >= dz * dz) {
			x = _joyMoveX >> 8;
			y = -(_joyMoveY >> 8);
		}
	}
}

bool CruAvatarMoverProcess::computeMouseAim(int32 &outCentideg, Direction &outDir) const {
	Ultima8Engine *engine = Ultima8Engine::get_instance();
	if (!engine)
		return false;

	Gump *desktop = engine->getDesktopGump();
	if (desktop && desktop->FindGump<ModalGump>())
		return false;

	// Right analog stick twin-stick aiming when gamepad is actively used
	if (_usingJoyAim) {
		if (!isJoyAimActive())
			return false;
		double dwx = 2.0 * _joyAimX + 4.0 * _joyAimY;
		double dwy = 4.0 * _joyAimY - 2.0 * _joyAimX;
		double deg = Math::rad2deg(atan2(dwx, -dwy));
		if (deg < 0.0)
			deg += 360.0;
		outCentideg = static_cast<int32>(deg * 100.0 + 0.5) % 36000;
		outDir = Direction_FromCentidegrees(outCentideg);
		return true;
	}

	GameMapGump *gameMap = engine->getGameMapGump();
	const Actor *avatar = getControlledActor();
	if (!gameMap || !avatar)
		return false;

	// Compute direction-independent weapon pivot matching CrosshairProcess::run()
	// (average of addFireAnimOffsets across all firing directions) so the ray
	// from pivot -> cursor is collinear with muzzle -> red crosshair at any distance,
	// without causing direction-flip oscillation when the cursor is close to the avatar.
	Point3 pivot = avatar->getLocation();
	MainShapeArchive *mainShapes = GameData::get_instance() ? GameData::get_instance()->getMainShapes() : nullptr;
	bool gotFireOffset = false;
	if (mainShapes) {
		Animation::Sequence fireanim = (avatar->isKneeling() ? Animation::kneelAndFire : Animation::attack);
		uint32 actionno = AnimDat::getActionNumberForSequence(fireanim, avatar);
		const AnimAction *animaction = mainShapes->getAnim(avatar->getShape(), actionno);
		if (animaction && animaction->getDirCount() > 0) {
			int32 sumX = 0, sumY = 0, sumZ = 0;
			int count = 0;
			const int step = (animaction->getDirCount() >= 16) ? 1 : 2;
			for (int d = 0; d < 16; d += step) {
				Direction dir = static_cast<Direction>(d);
				for (unsigned int f = 0; f < animaction->getSize(); ++f) {
					const AnimFrame &frame = animaction->getFrame(dir, f);
					if (frame.is_cruattack()) {
						sumX += frame.cru_attackx();
						sumY += frame.cru_attacky();
						sumZ += frame.cru_attackz();
						count++;
						break;
					}
				}
			}
			if (count > 0) {
				pivot.x += sumX / count;
				pivot.y += sumY / count;
				pivot.z += sumZ / count;
				gotFireOffset = true;
			}
		}
	}
	if (!gotFireOffset) {
		pivot = avatar->getCentre();
		pivot.z = avatar->getZ() + (avatar->isKneeling() ? 24 : 44);
	}

	// Project weapon pivot to GameMapGump space directly (read-only).
	// Do NOT call GameMapGump::GetLocationOfItem(), which mutates avatar->setupLerp()
	// before ActorAnimProcess runs and causes camera/avatar frame desync & flickering!
	Point3 c = CameraProcess::GetCameraLocation();
	int32 avx = (pivot.x - pivot.y) / 4 - (c.x - c.y) / 4;
	int32 avy = ((pivot.x + pivot.y) / 8 - pivot.z) - ((c.x + c.y) / 8 - c.z);

	// Align with the visible center of the red crosshair sprite (shape 0x4CC)
	if (mainShapes) {
		const Shape *chShape = mainShapes->getShape(0x4CC);
		if (chShape && chShape->frameCount() > 0) {
			const ShapeFrame *chFrame = chShape->getFrame(0);
			if (chFrame) {
				avx += -chFrame->_xoff + chFrame->_width / 2;
				avy += -chFrame->_yoff + chFrame->_height / 2;
			}
		}
	}

	int32 mx = 0, my = 0;
	Mouse::get_instance()->getMouseCoords(mx, my);
	gameMap->ScreenSpaceToGump(mx, my);

	int32 dx = mx - avx;
	int32 dy = my - avy;
	if (dx * dx + dy * dy < 16)
		return false;

	// Inverse of isometric projection: sx = (wx - wy) / 4, sy = (wx + wy) / 8
	double dwx = 2.0 * dx + 4.0 * dy;
	double dwy = 4.0 * dy - 2.0 * dx;
	// Match CrosshairProcess convention: 0 deg = dir_north (wx=0, wy<0), 90 deg = dir_east (wx>0, wy=0)
	double deg = Math::rad2deg(atan2(dwx, -dwy));
	if (deg < 0.0)
		deg += 360.0;

	outCentideg = static_cast<int32>(deg * 100.0 + 0.5) % 36000;
	outDir = Direction_FromCentidegrees(outCentideg);
	return true;
}

void CruAvatarMoverProcess::handleHangingMode() {
	// No hanging in crusader, this shouldn't happen?
	assert(false);
}

static bool _isAnimRunningJumping(Animation::Sequence anim) {
	return (anim == Animation::run || anim == Animation::combatRunSmallWeapon ||
			anim == Animation::combatRunLargeWeapon || anim == Animation::jumpForward);
}

static bool _isAnimStartRunning(Animation::Sequence anim) {
	return (anim == Animation::startRun || anim == Animation::startRunSmallWeapon /*||
			// don't test this as it overlaps with kneel :(
			anim == Animation::startRunLargeWeapon*/);
}

bool CruAvatarMoverProcess::checkOneShotMove(Direction direction) {
	Actor *avatar = getControlledActor();
	MainActor *mainactor = dynamic_cast<MainActor *>(avatar);

	static const MovementFlags oneShotFlags[] = {
		MOVE_ROLL_LEFT, MOVE_ROLL_RIGHT,
		MOVE_STEP_LEFT, MOVE_STEP_RIGHT,
		MOVE_STEP_FORWARD, MOVE_STEP_BACK,
		MOVE_SHORT_JUMP, MOVE_TOGGLE_CROUCH
	};

	static const Animation::Sequence oneShotAnims[] = {
		Animation::combatRollLeft, Animation::combatRollRight,
		Animation::slideLeft, Animation::slideRight,
		Animation::advance, Animation::retreat,
		Animation::jumpForward, Animation::kneelStartCru
	};

	static const Animation::Sequence oneShotKneelingAnims[] = {
		Animation::kneelCombatRollLeft, Animation::kneelCombatRollRight,
		Animation::slideLeft, Animation::slideRight,
		Animation::kneelingAdvance, Animation::kneelingRetreat,
		Animation::jumpForward, Animation::kneelEndCru
	};

	for (int i = 0; i < ARRAYSIZE(oneShotFlags); i++) {
		if (hasMovementFlags(oneShotFlags[i])) {
			Animation::Sequence anim = (avatar->isKneeling() ?
							oneShotKneelingAnims[i] : oneShotAnims[i]);

			if (!avatar->hasAnim(anim)) {
				clearMovementFlag(oneShotFlags[i]);
				return false;
			}

			// All the animations should finish with gun drawn, *except*
			// jump which should finish with gun stowed.  For other cases we should
			// toggle.
			bool incombat = avatar->isInCombat();
			bool isjump = (anim == Animation::jumpForward);
			if (mainactor && (incombat == isjump)) {
				mainactor->toggleInCombat();
			}

			clearMovementFlag(oneShotFlags[i]);

			if (anim == Animation::advance || anim == Animation::retreat ||
				anim == Animation::kneelingAdvance || anim == Animation::kneelingRetreat) {
				step(anim, direction);
			} else {
				avatar->doAnim(anim, direction);
			}
			return true;
		}
	}

	return false;
}

void CruAvatarMoverProcess::handleModernCombatMode() {
	Actor *avatar = getControlledActor();
	MainActor *mainactor = dynamic_cast<MainActor *>(avatar);
	const Animation::Sequence lastanim = avatar->getLastAnim();
	const Direction curdir = avatar->getDir();
	const bool stasis = Ultima8Engine::get_instance()->isAvatarInStasis();

	if (avatar->getMapNum() == REBEL_BASE_MAP) {
		avatar->clearInCombat();
		return;
	}

	_idleTime = 0;

	if (stasis)
		return;

	int32 aimCd = 0;
	Direction direction = (_avatarAngle >= 0 ? Direction_FromCentidegrees(_avatarAngle) : curdir);
	if (computeMouseAim(aimCd, direction)) {
		_avatarAngle = aimCd;
	}

	if (checkOneShotMove(direction))
		return;

	int x, y;
	getModernMoveAxes(x, y);

	// Spacebar: directional combat roll or jump
	if (hasMovementFlags(MOVE_MODERN_DODGE)) {
		clearMovementFlag(MOVE_MODERN_DODGE);
		Animation::Sequence dodgeAnim = avatar->isKneeling() ? Animation::kneelCombatRollRight : Animation::combatRollRight;
		Direction dodgeDir = direction;
		bool clearCombat = false;

		if (x != 0 || y != 0) {
			Direction moveDir = Direction_Get(y, x, dirmode_8dirs);
			int rel = (static_cast<int>(moveDir) - static_cast<int>(direction) + 16) % 16;
			if (rel >= 1 && rel <= 7) {
				dodgeAnim = avatar->isKneeling() ? Animation::kneelCombatRollRight : Animation::combatRollRight;
			} else if (rel >= 9 && rel <= 15) {
				dodgeAnim = avatar->isKneeling() ? Animation::kneelCombatRollLeft : Animation::combatRollLeft;
			} else if (avatar->hasAnim(Animation::jumpForward)) {
				dodgeAnim = Animation::jumpForward;
				dodgeDir = moveDir;
				clearCombat = true;
			}
		}

		if (!avatar->hasAnim(dodgeAnim) && avatar->hasAnim(Animation::jumpForward)) {
			dodgeAnim = Animation::jumpForward;
			clearCombat = true;
		}
		if (avatar->hasAnim(dodgeAnim)) {
			if (clearCombat)
				avatar->clearInCombat();
			if (avatar->animDirMode(dodgeAnim) == dirmode_8dirs)
				dodgeDir = static_cast<Direction>(dodgeDir - (static_cast<uint32>(dodgeDir) % 2));
			avatar->doAnim(dodgeAnim, dodgeDir);
			return;
		}
	}

	const bool wantsFire = hasMovementFlags(MOVE_ATTACKING) || _pendingFire;

	// Left-click fire: face mouse immediately and fire when cooldown is ready
	if (wantsFire) {
		if (avatar->getDir() != direction)
			avatar->setDir(direction);

		if (Kernel::get_instance()->getTickNum() >= _nextFireTick) {
			_pendingFire = false;
			tryAttack();
			return;
		}
	}

	// WASD movement
	if (x != 0 || y != 0) {
		Direction moveDir = Direction_Get(y, x, dirmode_8dirs);

		if (hasMovementFlags(MOVE_MODERN_AIM) || isJoyAimActive() || wantsFire) {
			// Aim-relative tactical strafing while holding right-click (aim) or left-click (fire)
			int rel = (static_cast<int>(moveDir) - static_cast<int>(direction) + 16) % 16;
			Animation::Sequence strafeAnim;

			if (avatar->isKneeling()) {
				if (rel <= 3 || rel >= 13)
					strafeAnim = Animation::kneelingAdvance;
				else if (rel >= 5 && rel <= 11)
					strafeAnim = Animation::kneelingRetreat;
				else if (rel == 4)
					strafeAnim = Animation::slideRight;
				else
					strafeAnim = Animation::slideLeft;
			} else {
				if (rel <= 2 || rel >= 14) {
					if (isRunActive() && avatar->hasAnim(Animation::combatRunSmallWeapon))
						strafeAnim = Animation::combatRunSmallWeapon;
					else
						strafeAnim = Animation::advance;
				} else if (rel >= 6 && rel <= 10) {
					strafeAnim = Animation::retreat;
				} else if (rel >= 3 && rel <= 5) {
					strafeAnim = Animation::slideRight;
				} else {
					strafeAnim = Animation::slideLeft;
				}
			}

			if (!avatar->hasAnim(strafeAnim)) {
				// Fallback for remote-controlled robots/mechs without strafe anims
				step(Animation::walk, moveDir);
				return;
			}

			Direction animDir = direction;
			if (avatar->animDirMode(strafeAnim) == dirmode_8dirs)
				animDir = static_cast<Direction>(animDir - (static_cast<uint32>(animDir) % 2));

			if (strafeAnim == Animation::slideLeft || strafeAnim == Animation::slideRight) {
				avatar->doAnim(strafeAnim, animDir);
			} else {
				// Avoid turn-animation stutter while sweeping mouse aim
				if (avatar->getDir() != animDir)
					avatar->setDir(animDir);
				step(strafeAnim, animDir);
			}
			return;
		}

		// Free 8-direction movement when not holding aim/fire
		if (avatar->isKneeling()) {
			if (avatar->hasAnim(Animation::kneelEndCru))
				avatar->doAnim(Animation::kneelEndCru, direction);
			avatar->clearActorFlag(Actor::ACT_KNEELING);
			return;
		}

		if (mainactor)
			mainactor->toggleInCombat();
		else
			avatar->clearInCombat();

		Animation::Sequence nextanim = Animation::walk;
		if (isRunActive()) {
			if (_isAnimRunningJumping(lastanim) || _isAnimStartRunning(lastanim) || lastanim == Animation::walk)
				nextanim = Animation::run;
			else
				nextanim = Animation::startRun;
		}
		step(nextanim, moveDir);
		_lastDesiredMoveDir = moveDir;
		return;
	}

	_lastDesiredMoveDir = dir_current;
	Animation::Sequence idleanim = avatar->isKneeling() ?
						Animation::kneel : Animation::combatStand;

	// Instant pose update without spawning a blocking readyWeapon/combatStand anim.
	// This keeps 16-direction mouse aiming at 60 FPS and eliminates first-shot / between-shot hitches.
	if (curdir != direction || lastanim != idleanim) {
		avatar->setDir(direction);
		avatar->setToStartOfAnim(idleanim);
	}
}

void CruAvatarMoverProcess::handleModernNormalMode() {
	Actor *avatar = getControlledActor();
	MainActor *mainactor = dynamic_cast<MainActor *>(avatar);
	const Animation::Sequence lastanim = avatar->getLastAnim();
	Direction direction = avatar->getDir();
	const bool stasis = Ultima8Engine::get_instance()->isAvatarInStasis();
	const bool rebelBase = (avatar->getMapNum() == REBEL_BASE_MAP);

	// Left-click (fire), right-click (aim), or right stick immediately enters combat mode
	if (!rebelBase && (hasMovementFlags(MOVE_ATTACKING | MOVE_MODERN_AIM) || isJoyAimActive() || _pendingFire)) {
		avatar->setInCombat(0);
		handleModernCombatMode();
		return;
	}

	uint32 currentIdleTime = _idleTime;
	_idleTime = 0;

	if (avatar->isInCombat()) {
		if (mainactor)
			mainactor->toggleInCombat();
	}

	if (stasis)
		return;

	if (checkOneShotMove(direction))
		return;

	int x, y;
	getModernMoveAxes(x, y);

	// Spacebar out of combat: short jump in movement direction (or facing direction)
	if (hasMovementFlags(MOVE_MODERN_DODGE)) {
		clearMovementFlag(MOVE_MODERN_DODGE);
		Direction jumpDir = (x != 0 || y != 0) ? Direction_Get(y, x, dirmode_8dirs) : direction;
		if (avatar->hasAnim(Animation::jumpForward)) {
			if (avatar->animDirMode(Animation::jumpForward) == dirmode_8dirs)
				jumpDir = static_cast<Direction>(jumpDir - (static_cast<uint32>(jumpDir) % 2));
			avatar->doAnim(Animation::jumpForward, jumpDir);
			return;
		}
	}

	Animation::Sequence nextanim = Animation::walk;
	if (isRunActive()) {
		if (lastanim == Animation::run
			|| lastanim == Animation::startRun
			|| lastanim == Animation::startRunSmallWeapon
			|| lastanim == Animation::combatRunSmallWeapon
			|| lastanim == Animation::walk) {
			nextanim = Animation::run;
		} else {
			nextanim = Animation::startRun;
		}
	}

	if (x != 0 || y != 0) {
		direction = Direction_Get(y, x, dirmode_8dirs);
		_lastDesiredMoveDir = direction;
		step(nextanim, direction);
		return;
	}

	_lastDesiredMoveDir = dir_current;
	if (avatar->isBusy())
		return;

	Animation::Sequence idleanim = avatar->isKneeling() ?
						Animation::kneel : Animation::stand;
	if (lastanim != idleanim && currentIdleTime == 0) {
		avatar->setDir(direction);
		avatar->setToStartOfAnim(idleanim);
		return;
	}

	_idleTime = currentIdleTime + 1;
}

void CruAvatarMoverProcess::handleCombatMode() {
	if (Ultima8Engine::get_instance()->isModernControls()) {
		handleModernCombatMode();
		return;
	}

	Actor *avatar = getControlledActor();
	MainActor *mainactor = dynamic_cast<MainActor *>(avatar);
	const Animation::Sequence lastanim = avatar->getLastAnim();
	Direction direction = (_avatarAngle >= 0 ? Direction_FromCentidegrees(_avatarAngle) : avatar->getDir());
	const Direction curdir = avatar->getDir();
	const bool stasis = Ultima8Engine::get_instance()->isAvatarInStasis();

	if (avatar->getMapNum() == REBEL_BASE_MAP) {
		avatar->clearInCombat();
		return;
	}

	// never idle when in combat
	_idleTime = 0;

	if (stasis)
		return;

	if (checkOneShotMove(direction))
		return;

	if (hasMovementFlags(MOVE_FORWARD)) {
		Animation::Sequence nextanim;
		if (hasMovementFlags(MOVE_STEP)) {
			nextanim = avatar->isKneeling() ?
							Animation::kneelingAdvance : Animation::advance;
		} else if (isRunActive() && avatar->hasAnim(Animation::combatRunSmallWeapon)) {
			// Take a step before running
			if (lastanim == Animation::walk || _isAnimRunningJumping(lastanim) || _isAnimStartRunning(lastanim))
				nextanim = Animation::combatRunSmallWeapon;
			else
				nextanim = Animation::startRunSmallWeapon;
		} else if (hasMovementFlags(MOVE_JUMP) && avatar->hasAnim(Animation::jumpForward)) {
			if (lastanim == Animation::walk || lastanim == Animation::run || lastanim == Animation::combatRunSmallWeapon)
				nextanim = Animation::jumpForward;
			else
				nextanim = Animation::jump;
			// Jump always ends out of combat
			avatar->clearInCombat();
		} else if (avatar->isKneeling()) {
			avatar->doAnim(Animation::kneelEndCru, direction);
			avatar->clearActorFlag(Actor::ACT_KNEELING);
			return;
		} else {
			// moving forward from combat stows weapon
			nextanim = Animation::walk;
			if (mainactor)
				mainactor->toggleInCombat();
		}

		// Ensure the dir we are about to use is valid
		if (avatar->animDirMode(nextanim) == dirmode_8dirs)
			direction = static_cast<Direction>(direction - (static_cast<uint32>(direction) % 2));

		// don't check weapon here, Avatar can go straight from drawn-weapon to
		// walking forward.
		step(nextanim, direction);
		return;
	} else if (hasMovementFlags(MOVE_BACK)) {
		Animation::Sequence nextanim;
		if (hasMovementFlags(MOVE_JUMP)) {
			if (!avatar->isKneeling() && avatar->hasAnim(Animation::kneelStartCru)) {
				nextanim = Animation::kneelStartCru;
				avatar->setActorFlag(Actor::ACT_KNEELING);
			} else {
				// Do nothing if already kneeling
				return;
			}
		} else {
			nextanim = Animation::retreat;
		}
		step(nextanim, direction);
		return;
	} else if (hasMovementFlags(MOVE_STEP)) {
		if (avatar->isKneeling()) {
			avatar->doAnim(Animation::kneelEndCru, direction);
			return;
		} else {
			if (hasMovementFlags(MOVE_TURN_LEFT)) {
				avatar->doAnim(Animation::slideLeft, direction);
				return;
			} else if (hasMovementFlags(MOVE_TURN_RIGHT)) {
				avatar->doAnim(Animation::slideRight, direction);
				return;
			}
		}
	} else if (hasMovementFlags(MOVE_JUMP)) {
		if (hasMovementFlags(MOVE_TURN_LEFT)) {
			if (avatar->isKneeling())
				avatar->doAnim(Animation::kneelCombatRollLeft, direction);
			else
				avatar->doAnim(Animation::combatRollLeft, direction);
			return;
		} else if (hasMovementFlags(MOVE_TURN_RIGHT)) {
			if (avatar->isKneeling())
				avatar->doAnim(Animation::kneelCombatRollRight, direction);
			else
				avatar->doAnim(Animation::combatRollRight, direction);
			return;
		}
	}

	int x, y;
	getMovementFlagAxes(x, y);
	if (x != 0 || y != 0) {
		Direction nextdir = (_avatarAngle >= 0 ? Direction_FromCentidegrees(_avatarAngle) : avatar->getDir());

		if (checkTurn(nextdir, true))
			return;

		Animation::Sequence nextanim = Animation::combatStand;
		if ((lastanim == Animation::run || lastanim == Animation::combatRunSmallWeapon) && !isRunActive()) {
			// want to go back to combat mode  from run
			nextanim = Animation::stopRunningAndDrawSmallWeapon;
		} else if (hasMovementFlags(MOVE_BACK)) {
			nextanim = Animation::retreat;
			nextdir = Direction_Invert(direction);
		}

		if (isRunActive()) {
			nextanim = Animation::combatRunSmallWeapon;
		}

		Animation::Sequence wpnanim = Animation::checkWeapon(nextanim, lastanim);
		step(wpnanim, nextdir);
		return;
	}

	Animation::Sequence idleanim = avatar->isKneeling() ?
						Animation::kneel : Animation::combatStand;

	if (curdir != direction) {
		// Slight hack: don't "wait" for this - we want to keep turning smooth,
		// and the process will not do anything else if an anim is active, so
		// it's safe.
		avatar->doAnim(idleanim, direction);
		return;
	}

	if (hasMovementFlags(MOVE_ATTACKING) && !hasMovementFlags(MOVE_FORWARD | MOVE_BACK)) {
		tryAttack();
		return;
	}

	if (_isAnimRunningJumping(lastanim) || _isAnimStartRunning(idleanim)) {
		idleanim = Animation::stopRunningAndDrawSmallWeapon;
	}

	// Not doing anything in particular? stand.
	if (lastanim != idleanim) {
		Animation::Sequence nextanim = Animation::checkWeapon(idleanim, lastanim);
		waitFor(avatar->doAnim(nextanim, direction));
	}
}

void CruAvatarMoverProcess::handleNormalMode() {
	if (Ultima8Engine::get_instance()->isModernControls()) {
		handleModernNormalMode();
		return;
	}

	Actor *avatar = getControlledActor();
	MainActor *mainactor = dynamic_cast<MainActor *>(avatar);
	const Animation::Sequence lastanim = avatar->getLastAnim();
	Direction direction = avatar->getDir();
	const bool stasis = Ultima8Engine::get_instance()->isAvatarInStasis();
	const bool rebelBase = (avatar->getMapNum() == REBEL_BASE_MAP);

	if (!rebelBase && hasMovementFlags(MOVE_STEP | MOVE_JUMP) && hasMovementFlags(MOVE_ANY_DIRECTION | MOVE_TURN_LEFT | MOVE_TURN_RIGHT)) {
		// All jump and step movements in crusader are handled identically
		// whether starting from combat mode or not.
		avatar->setInCombat(0);
		handleCombatMode();
		return;
	}

	// Store current idle time. (Also see end of function.)
	uint32 currentIdleTime = _idleTime;
	_idleTime = 0;

	// User toggled combat while in combatRun
	if (avatar->isInCombat()) {
		if (mainactor)
			mainactor->toggleInCombat();
	}

	if (!hasMovementFlags(MOVE_ANY_DIRECTION) && lastanim == Animation::run) {
		// if we were running, slow to a walk before stopping
		// (even in stasis)
		Animation::Sequence nextanim;
		if (rebelBase) {
			nextanim = Animation::stand;
		} else {
			nextanim = Animation::stopRunningAndDrawSmallWeapon;
			// Robots don't slow down from  running
			if (!avatar->hasAnim(nextanim))
				nextanim = Animation::stand;
		}
		waitFor(avatar->doAnim(nextanim, direction));
		avatar->setInCombat(0);
		return;
	}

	// can't do any new actions if in stasis
	if (stasis)
		return;

	if (checkOneShotMove(direction))
		return;

	bool moving = (lastanim == Animation::step || lastanim == Animation::run || lastanim == Animation::walk);

	DirectionMode dirmode = avatar->animDirMode(Animation::step);

	//  if we are trying to move, allow change direction only after move occurs to avoid spinning
	if (moving || !hasMovementFlags(MOVE_FORWARD | MOVE_BACK)) {
		direction = getTurnDirForTurnFlags(direction, dirmode);
	}

	Animation::Sequence nextanim = Animation::walk;

	if (isRunActive()) {
		if (lastanim == Animation::run
			|| lastanim == Animation::startRun
			|| lastanim == Animation::startRunSmallWeapon
			|| lastanim == Animation::combatRunSmallWeapon
			|| lastanim == Animation::walk) {
			// keep running
			nextanim = Animation::run;
		} else {
			// start running
			nextanim = Animation::startRun;
		}
	}

	if (hasMovementFlags(MOVE_FORWARD)) {
		step(nextanim, direction);
		return;
	}

	if (!rebelBase && hasMovementFlags(MOVE_BACK)) {
		if (mainactor)
			mainactor->toggleInCombat();
		step(Animation::retreat, direction);
		return;
	}

	int x, y;
	getMovementFlagAxes(x, y);

	if (x != 0 || y != 0) {
		direction = Direction_Get(y, x, dirmode_8dirs);
		step(nextanim, direction);
		return;
	}

	if (checkTurn(direction, moving))
		return;

	// doing another animation?
	if (avatar->isBusy())
		return;

	if (hasMovementFlags(MOVE_ATTACKING) && !hasMovementFlags(MOVE_FORWARD | MOVE_BACK)) {
		tryAttack();
		return;
	}

	// not doing anything in particular? stand (or stay kneeling if crouched by usecode)
	Animation::Sequence idleanim = avatar->isKneeling() ?
						Animation::kneel : Animation::stand;
	if (lastanim != idleanim && currentIdleTime == 0) {
		waitFor(avatar->doAnim(idleanim, direction));
		return;
	}

	// idle
	_idleTime = currentIdleTime + 1;
}

void CruAvatarMoverProcess::step(Animation::Sequence action, Direction direction,
							  bool adjusted) {
	Actor *avatar = getControlledActor();

	// For "start run" animations, don't call it a success unless we can actually run
	Animation::Sequence testaction = _isAnimStartRunning(action) ? Animation::run : action;

	Animation::Result res = avatar->tryAnim(testaction, direction);
	Animation::Result initialres = res;

	if (res != Animation::SUCCESS) {
		if (Ultima8Engine::get_instance()->isModernControls()) {
			// Modern controls: never teleport the Silencer sideways around obstacles
			// (which jolts the camera when brushing walls/crates/railings).
			// For free walk/run movement, smoothly slide along angled walls via
			// an adjacent 45-degree walking direction when exactly one side is open.
			if (action == Animation::walk || action == Animation::run || action == Animation::startRun) {
				Direction dirL = Direction_OneLeft(direction, dirmode_8dirs);
				Direction dirR = Direction_OneRight(direction, dirmode_8dirs);
				bool leftOk = (avatar->tryAnim(testaction, dirL) == Animation::SUCCESS);
				bool rightOk = (avatar->tryAnim(testaction, dirR) == Animation::SUCCESS);
				if (leftOk != rightOk) {
					direction = leftOk ? dirL : dirR;
					res = Animation::SUCCESS;
				}
			}
		} else {
			World *world = World::get_instance();
			const CurrentMap *currentmap = world->getCurrentMap();

			// Search right/left gradually increasing distance to see if we can make the move work.

			Direction dir_right = Direction_TurnByDelta(direction, 4, dirmode_16dirs);
			Direction dir_left = Direction_TurnByDelta(direction, -4, dirmode_16dirs);
			Point3 origpt = avatar->getLocation();

			int32 dims[3];
			avatar->getFootpadWorld(dims[0], dims[1], dims[2]);

			// Double the values in original to match our coordinate space
			static const int ADJUSTMENTS[] = {0x20, 0x20, 0x40, 0x40, 0x60, 0x60,
				0x80, 0x80, 0xA0, 0xA0};

			for (int i = 0; i < ARRAYSIZE(ADJUSTMENTS); i++) {
				Direction testdir = (i % 2 ? dir_left : dir_right);
				int32 x = origpt.x + Direction_XFactor(testdir) * ADJUSTMENTS[i];
				int32 y = origpt.y + Direction_YFactor(testdir) * ADJUSTMENTS[i];
				int32 z = origpt.z;

				//
				// Check if we can slide from the original point to a different
				// start point (otherwise we might pop through walls, lasers, etc).
				// This is like Item::collideMove, but we want to stop on any blockers
				// and not trigger any events
				//
				bool startvalid = true;
				Common::List<CurrentMap::SweepItem> collisions;
				Point3 end(x, y, z);
				avatar->setLocation(origpt);
				currentmap->sweepTest(origpt, end, dims, avatar->getShapeInfo()->_flags,
									  avatar->getObjId(), true, &collisions);
				for (const auto &collision : collisions) {
					if (!collision._touching && collision._blocking) {
						startvalid = false;
						break;
					}
				}

				if (startvalid) {
					avatar->setLocation(x, y, z);
					res = avatar->tryAnim(testaction, direction);
					if (res == Animation::SUCCESS) {
						// move to starting point for real (trigger fast area updates etc)
						avatar->setLocation(origpt);
						avatar->move(x, y, z);
						break;
					}
				}
			}

			if (res != Animation::SUCCESS) {
				// reset location and result (in case it's END_OFF_LAND now)
				// couldn't find a better move.
				avatar->setLocation(origpt);
				res = initialres;
			}
		}
	}

	if ((action == Animation::step || action == Animation::run ||
		 action == Animation::startRun || action == Animation::walk)
		&& res == Animation::FAILURE) {
		action = Animation::stand;
	}
	else if ((action == Animation::advance || action == Animation::retreat ||
		 action == Animation::combatRunSmallWeapon ||
		 action == Animation::startRunSmallWeapon)
		&& res == Animation::FAILURE) {
		action = Animation::combatStand;
	}

	bool moving = _isAnimRunningWalking(action);

	if (Ultima8Engine::get_instance()->isModernControls()) {
		avatar->setDir(direction);
		if (res == Animation::FAILURE && (action == Animation::stand || action == Animation::combatStand)) {
			avatar->setToStartOfAnim(action);
			return;
		}
	} else if (checkTurn(direction, moving)) {
		return;
	}

	//debug(6, "Cru avatar step: picked action %d dir %d (test result %d)", action, direction, res);
	avatar->doAnim(action, direction);
}

void CruAvatarMoverProcess::tryAttack() {
	// Don't do it while this process is waiting
	if (is_suspended())
		return;

	Actor *avatar = getControlledActor();
	if (!avatar || avatar->getMapNum() == REBEL_BASE_MAP || avatar->isBusy())
		return;

	Item *wpn = getItem(avatar->getActiveWeapon());
	if (!wpn || !wpn->getShapeInfo() || !wpn->getShapeInfo()->_weaponInfo)
		return;

	Kernel *kernel = Kernel::get_instance();
	if (kernel->getTickNum() < _nextFireTick)
		return;

	if (!avatar->isInCombat()) {
		avatar->setInCombat(0);
	}

	AudioProcess *audio = AudioProcess::get_instance();
	const WeaponInfo *wpninfo = wpn->getShapeInfo()->_weaponInfo;

	if (avatar->getObjId() != kMainActorId) {
		// Non-avatar NPCs never need to reload or run out of energy.
		Animation::Sequence fireanim = (avatar->isKneeling() ?
										Animation::kneelAndFire : Animation::attack);
		waitFor(avatar->doAnim(fireanim, avatar->getDir()));
		return;
	}

	bool infAmmo = Ultima8Engine::get_instance()->isCheatInfiniteAmmo();
	int shotsleft;
	if (infAmmo) {
		shotsleft = wpninfo->_ammoShape ? MAX<int>(1, wpn->getQuality()) : 1;
	} else if (wpninfo->_ammoShape) {
		shotsleft = wpn->getQuality();
	} else if (wpninfo->_energyUse) {
		shotsleft = avatar->getMana() / wpninfo->_energyUse;
	} else {
		shotsleft = 1;
	}

	if (!shotsleft) {
		Item *ammo = avatar->getFirstItemWithShape(wpninfo->_ammoShape, true);
		if (ammo) {
			// reload now
			// SGA1 is special, it reloads every shot.
			if (wpn->getShape() == 0x332)
				_SGA1Loaded = true;

			wpn->setQuality(wpninfo->_clipSize);
			ammo->setQuality(ammo->getQuality() - 1);
			if (ammo->getQuality() == 0)
				ammo->destroy();

			if (wpninfo->_reloadSound) {
				audio->playSFX(0x2a, 0x80, avatar->getObjId(), 1);
			}
			if (avatar->getObjId() == kMainActorId && !avatar->isKneeling()) {
				avatar->doAnim(Animation::reloadSmallWeapon, dir_current);
			}

			_nextFireTick = kernel->getTickNum() + 15;
		} else {
			// no shots left
			audio->playSFX(0x2a, 0x80, avatar->getObjId(), 1);
			_nextFireTick = kernel->getTickNum() + 20;
		}
	} else {
		// Check for SGA1 reload anim (which happens every shot)
		if (wpn->getShape() == 0x332 && !avatar->isKneeling() && !_SGA1Loaded) {
			if (wpninfo->_reloadSound) {
				audio->playSFX(0x2a, 0x80, avatar->getObjId(), 1);
			}
			if (avatar->getObjId() == kMainActorId) {
				avatar->doAnim(Animation::reloadSmallWeapon, dir_current);
			}
			_SGA1Loaded = true;
		} else {
			Direction dir = avatar->getDir();
			// Fire event happens from animation
			Animation::Sequence fireanim = (avatar->isKneeling() ?
											Animation::kneelAndFire : Animation::attack);
			uint16 fireanimpid = avatar->doAnim(fireanim, dir);

			if (wpn->getShape() == 0x332)
				_SGA1Loaded = false;

			// Use a shot up
			if (!infAmmo) {
				if (wpninfo->_ammoShape) {
					wpn->setQuality(shotsleft - 1);
				} else if (wpninfo->_energyUse) {
					avatar->setMana(avatar->getMana() - wpninfo->_energyUse);
				}
			}

			// Check if we should alert nearby NPCs
			checkForAlertingNPCs();

			if (wpninfo->_shotDelay) {
				_nextFireTick = kernel->getTickNum() + wpninfo->_shotDelay;
			} else {
				waitFor(fireanimpid);
			}
		}
	}
}

void CruAvatarMoverProcess::checkForAlertingNPCs() {
	uint32 nowtick = Kernel::get_instance()->getTickNum();
	if (nowtick - _lastNPCAlertTick < 240)
		return;

	_lastNPCAlertTick = nowtick;
	uint16 controllednpc = World::get_instance()->getControlledNPCNum();
	for (int i = 2; i < 256; i++) {
		if (i == controllednpc)
			continue;

		Actor *a = getActor(i);
		if (!a || a->isDead() || !a->isOnScreen())
			continue;

		if (!a->isInCombat()) {
			uint16 currentactivity = a->getCurrentActivityNo();
			uint16 activity2 = a->getDefaultActivity(2);
			if (currentactivity == activity2) {
				// note: original game also seems to check surrendering flag here?
				if (currentactivity == 8) {
					// Was guarding, attack!
					a->setActivity(5);
				}
			} else {
				uint16 range = 0;
				uint32 npcshape = a->getShape();
				if (npcshape == 0x2f5 || npcshape == 0x2f6 || npcshape == 0x2f7 ||
					(GAME_IS_REMORSE && (npcshape == 0x595 || npcshape == 0x597)) ||
					(GAME_IS_REGRET && (npcshape == 0x344 || npcshape == 0x384))) {
					Actor *c = getActor(controllednpc);
					if (c)
						range = a->getRangeIfVisible(*c);
				} else {
					range = 1;
				}
				if (range) {
					a->setActivity(a->getDefaultActivity(2));
				}
			}
		} else {
			// Was guarding, attack!
			a->setActivity(5);
		}
	}
}

void CruAvatarMoverProcess::saveData(Common::WriteStream *ws) {
	AvatarMoverProcess::saveData(ws);
	ws->writeSint32LE(_avatarAngle);
	ws->writeByte(_SGA1Loaded ? 1 : 0);

	// We don't bother saving _lastNPCAlertTick or _nextFireTick, they both
	// will get reset to 0 which will behave almost identically in practice.
}

bool CruAvatarMoverProcess::loadData(Common::ReadStream *rs, uint32 version) {
	if (!AvatarMoverProcess::loadData(rs, version)) return false;
	_avatarAngle = rs->readSint32LE();
	_SGA1Loaded = (rs->readByte() != 0);
	return true;
}

} // End of namespace Ultima8
} // End of namespace Ultima
