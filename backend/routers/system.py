"""System control: start/stop relay, reset cycles, clear logs, state, relay status, info."""

import asyncio
import logging
from fastapi import APIRouter, Body, Depends, HTTPException, Query

import aiosqlite

from db import (
    clear_readings,
    get_controller_id,
    get_system_state,
    reset_cycles as db_reset_cycles,
    set_system_active,
)
from deps import get_broadcaster, get_db, get_relay
from relay_controller import RelayController
from schemas.system import (
    ClearLogsResponse,
    RelayStatus,
    SystemActionResponse,
    SystemState,
)
from services.broadcast import Broadcaster

log = logging.getLogger("sensorhub.router.system")
router = APIRouter(tags=["system"])


def _frame(state: dict, relay: RelayController) -> dict:
    return {"type": "system_state", **state, **relay.motor_fields()}


# drive commands and the timed-stop deadline change together: a start arriving while the timed stop
# is stopping the drum must not be undone by it
_drive_lock = asyncio.Lock()
STOP_RETRY_S = 2.0


def _cancel_timer(relay: RelayController) -> None:
    if relay.stop_task and not relay.stop_task.done():
        relay.stop_task.cancel()
    relay.stop_task = None
    relay.stop_at = None


@router.get("/state", response_model=SystemState)
async def read_state(db: aiosqlite.Connection = Depends(get_db)) -> SystemState:
    state = await get_system_state(db)
    return SystemState(**state)


@router.post("/start", response_model=SystemActionResponse)
async def start_system(
    db: aiosqlite.Connection = Depends(get_db),
    relay: RelayController = Depends(get_relay),
    broadcaster: Broadcaster = Depends(get_broadcaster),
    forMs: int | None = Query(default=None),
) -> SystemActionResponse:
    async with _drive_lock:
        success = await relay.start()
        # change the deadline only if the start worked: a failed start must not remove the auto-stop
        # of a drum that is still turning
        if success:
            _cancel_timer(relay)
            if forMs and forMs > 0:
                delay = min(forMs, 24 * 3600 * 1000) / 1000
                loop = asyncio.get_running_loop()
                relay.stop_at = loop.time() + delay

                async def timed_stop() -> None:
                    await asyncio.sleep(delay)
                    me = asyncio.current_task()
                    while True:
                        async with _drive_lock:
                            if relay.stop_task is not me:
                                return  # a newer start or stop replaced this deadline
                            if await relay.stop():
                                relay.stop_task = None
                                relay.stop_at = None
                                await set_system_active(db, False)
                                await broadcaster.broadcast(_frame(await get_system_state(db), relay))
                                log.info("Timed run finished, drum stopped")
                                return
                        # keep trying: the drum must not run on forever
                        log.warning("Timed stop not confirmed by the relay, retrying in %.0f s", STOP_RETRY_S)
                        await asyncio.sleep(STOP_RETRY_S)

                relay.stop_task = loop.create_task(timed_stop())
            await set_system_active(db, True)
    state = await get_system_state(db)
    await broadcaster.broadcast(_frame(state, relay))
    log.info("System started%s", f" for {forMs} ms" if forMs else "")
    return SystemActionResponse(success=success, state=SystemState(**state))


@router.post("/stop", response_model=SystemActionResponse)
async def stop_system(
    db: aiosqlite.Connection = Depends(get_db),
    relay: RelayController = Depends(get_relay),
    broadcaster: Broadcaster = Depends(get_broadcaster),
) -> SystemActionResponse:
    async with _drive_lock:
        success = await relay.stop()
        if success:
            _cancel_timer(relay)
            await set_system_active(db, False)
    state = await get_system_state(db)
    await broadcaster.broadcast(_frame(state, relay))
    log.info("System stopped")
    return SystemActionResponse(success=success, state=SystemState(**state))


@router.post("/reset-cycles", response_model=SystemActionResponse)
async def reset_cycle_count(
    db: aiosqlite.Connection = Depends(get_db),
    relay: RelayController = Depends(get_relay),
    broadcaster: Broadcaster = Depends(get_broadcaster),
) -> SystemActionResponse:
    await db_reset_cycles(db)
    state = await get_system_state(db)
    await broadcaster.broadcast(_frame(state, relay))
    log.info("Cycles reset")
    return SystemActionResponse(success=True, state=SystemState(**state))


@router.post("/clear-logs", response_model=ClearLogsResponse)
async def clear_logs(
    db: aiosqlite.Connection = Depends(get_db),
    broadcaster: Broadcaster = Depends(get_broadcaster),
) -> ClearLogsResponse:
    await clear_readings(db)
    await broadcaster.broadcast({"type": "logs_cleared"})
    log.info("Readings cleared")
    return ClearLogsResponse(success=True)


@router.get("/info")
async def system_info(db: aiosqlite.Connection = Depends(get_db)) -> dict:
    # the server's clock is the computer's, so it is always set
    return {"controllerId": await get_controller_id(db), "firmware": "python-backend", "timeSynced": True}


@router.get("/relay-status", response_model=RelayStatus)
async def relay_status(relay: RelayController = Depends(get_relay)) -> RelayStatus:
    status = await relay.get_status()
    return RelayStatus(**status)


def _motor_status(relay: RelayController) -> dict:
    f = relay.motor_fields()
    return {"type": "mock" if relay.supports_motor else "shelly", "running": relay.is_on, **f}


@router.get("/motor-status")
async def motor_status(relay: RelayController = Depends(get_relay)) -> dict:
    return _motor_status(relay)


@router.post("/speed")
async def set_speed(
    body: dict = Body(...),
    db: aiosqlite.Connection = Depends(get_db),
    relay: RelayController = Depends(get_relay),
    broadcaster: Broadcaster = Depends(get_broadcaster),
) -> dict:
    if not relay.supports_motor:
        raise HTTPException(400, "This drive does not support speed control.")
    pct = body.get("percent")
    if not isinstance(pct, (int, float)) or not 0 <= pct <= 100:
        raise HTTPException(400, "percent must be 0 to 100.")
    relay.speed = int(pct)
    log.info("Speed %d%% (mock)", relay.speed)
    await broadcaster.broadcast(_frame(await get_system_state(db), relay))
    return _motor_status(relay)


@router.post("/direction")
async def set_direction(
    body: dict = Body(...),
    db: aiosqlite.Connection = Depends(get_db),
    relay: RelayController = Depends(get_relay),
    broadcaster: Broadcaster = Depends(get_broadcaster),
) -> dict:
    if not relay.supports_motor:
        raise HTTPException(400, "This drive does not support direction control.")
    d = body.get("direction")
    if d not in ("forward", "reverse"):
        raise HTTPException(400, "direction must be 'forward' or 'reverse'.")
    relay.forward = d == "forward"
    log.info("Direction %s (mock)", d)
    await broadcaster.broadcast(_frame(await get_system_state(db), relay))
    return _motor_status(relay)


@router.post("/time")
async def set_time() -> dict:
    # the server uses the computer's clock
    return {"success": True, "applied": False, "source": "system"}
