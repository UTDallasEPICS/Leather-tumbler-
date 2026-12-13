"use client"

// The drum follows the recipe: starting a step's countdown turns the drum, pausing it stops it.
//
//   run step            timer counting down  -> drum on until the countdown ends
//   rest step           timer counting down  -> drum stopped
//   intermittent step   timer counting down  -> drum on in each block's run phase, stopped in between
//   extra running       counting down        -> drum on until it ends
//   any of these paused, finished, or the step marked done -> drum stopped
//
// Every start carries the time left (forMs), so the controller stops the drum by itself when it runs
// out, even if the phone is closed or out of range. Only changes are acted on: the Start/Stop drum
// button still works in between, and a step without a countdown leaves the drum alone.

import { useEffect, useRef } from "react"
import { useDashboard } from "@/lib/dashboard-context"
import { cycleAt, extraClock, mainClock, phaseOf, stepStateOf, type Run } from "@/lib/runs"
import { clockNow } from "@/lib/run-sync"
import { useTumblers } from "@/lib/tumblers"

export interface DrumPlan {
  on: boolean
  /** for on: how long until the drum should stop */
  forMs: number
  /** changes whenever a new segment begins, so each one is commanded once */
  segment: string
}

/** What the run's current step wants from the drum right now; null when it doesn't say. */
export function drumPlan(run: Run, now: number): DrumPlan | null {
  if (run.status !== "active") return null
  const ph = phaseOf(run)
  if (ph.kind !== "step") return null
  const s = stepStateOf(run, ph.key)
  const base = `${run.id}:${ph.key}`

  if (s.extra) {
    const x = extraClock(s, now)!
    return x.ticking
      ? { on: true, forMs: x.remaining, segment: `${base}:extra${s.extraTotalMin}:on` }
      : { on: false, forMs: 0, segment: `${base}:extra${s.extraTotalMin}:off` }
  }

  const a = ph.step.action
  const c = mainClock(ph.step, s, now)
  if (!a || !c || !s.timer) return null // no countdown, or not started yet
  if (!c.ticking) return { on: false, forMs: 0, segment: `${base}:off` }

  if (a.kind === "run") return { on: true, forMs: c.remaining, segment: `${base}:on` }
  if (a.kind === "rest") return { on: false, forMs: 0, segment: `${base}:rest` }
  if (a.kind === "intermittent") {
    const cy = cycleAt(a, c.elapsed)
    return cy.phase === "run"
      ? { on: true, forMs: Math.min(cy.phaseRemaining, c.remaining), segment: `${base}:c${cy.index}:on` }
      : { on: false, forMs: 0, segment: `${base}:c${cy.index}:rest` }
  }
  return null
}

/** Runs inside RunsProvider; drives each tumbler that has an active run. */
export function useRecipeDrive(runs: Run[]) {
  const { start, stop } = useDashboard()
  const { tumblers, toggleDemo } = useTumblers()
  const live = useRef({ runs, tumblers, start, stop, toggleDemo })
  live.current = { runs, tumblers, start, stop, toggleDemo }
  /** tumbler id -> last segment acted on (or seen, on the first look) */
  const last = useRef(new Map<number, { segment: string | null; on: boolean }>())
  const busy = useRef(new Set<number>())

  useEffect(() => {
    const tick = () => {
      const { runs, tumblers, start, stop, toggleDemo } = live.current
      const now = clockNow()
      for (const t of tumblers) {
        if (!t.online || busy.current.has(t.id)) continue
        const run = runs.find((r) => r.tumblerId === t.id && r.status === "active")
        const plan = run ? drumPlan(run, now) : null
        const prev = last.current.get(t.id)

        let want: { on: boolean; forMs: number } | null = null
        if (plan) {
          if (prev?.segment === plan.segment) continue
          // first look after opening the app: only refresh the deadline of a drum that is already
          // turning. Never start one here (someone may have stopped it by hand, with the lid open),
          // and don't stop a drum someone may have started by hand.
          if (prev) want = plan
          else if (plan.on && t.running) want = plan
        } else if (prev?.on && prev.segment !== null) {
          want = { on: false, forMs: 0 } // the step that turned the drum on is over (marked done, run ended)
        }
        last.current.set(t.id, { segment: plan?.segment ?? null, on: plan?.on ?? false })
        if (!want) continue

        if (!t.isReal) {
          if (t.running !== want.on) toggleDemo(t.id)
          continue
        }
        busy.current.add(t.id)
        const done = () => busy.current.delete(t.id)
        const p = want.on ? start({ forMs: want.forMs, quiet: true, auto: true }) : stop({ quiet: true })
        // on failure, remember the opposite so the next tick tries again
        const retry = () => last.current.set(t.id, { segment: "retry", on: !want.on })
        void p
          .then((ok) => {
            if (!ok) retry()
          })
          .catch(retry)
          .finally(done)
      }
    }
    const id = setInterval(tick, 1000)
    tick()
    return () => clearInterval(id)
  }, [])
}
