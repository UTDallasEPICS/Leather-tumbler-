"use client"

// Speed and direction for drives that have them (Cytron MD20A, H-bridge). On/off-only drives
// (Shelly, relay) report no support and this renders nothing.

import { useEffect, useState } from "react"
import { RotateCcw, RotateCw, Timer } from "lucide-react"
import { useDashboard } from "@/lib/dashboard-context"
import type { TumblerInfo } from "@/lib/tumblers"
import { Slider } from "@/components/ui/slider"
import { cn } from "@/lib/utils"

const fmt = (ms: number) => {
  const s = Math.max(0, Math.round(ms / 1000))
  const h = Math.floor(s / 3600)
  const m = Math.floor((s % 3600) / 60)
  const ss = String(s % 60).padStart(2, "0")
  return h ? `${h}:${String(m).padStart(2, "0")}:${ss}` : `${m}:${ss}`
}

export function MotorControls({ t, className }: { t: TumblerInfo; className?: string }) {
  const { motor, setSpeed, setDirection } = useDashboard()
  const [draft, setDraft] = useState(motor.speed)
  const [dragging, setDragging] = useState(false)
  const [busy, setBusy] = useState(false)
  const [error, setError] = useState<string | null>(null)
  const [now, setNow] = useState(() => Date.now())

  useEffect(() => {
    if (!dragging) setDraft(motor.speed)
  }, [motor.speed, dragging])
  useEffect(() => {
    if (!motor.stopAt) return
    const id = setInterval(() => setNow(Date.now()), 1000)
    return () => clearInterval(id)
  }, [motor.stopAt])

  if (!t.isReal || !t.online || (!motor.supportsSpeed && !motor.supportsDirection)) return null

  const commitSpeed = async (v: number) => {
    setDragging(false)
    setError(null)
    if (!(await setSpeed(v))) {
      setError("Couldn't change the speed")
      setDraft(motor.speed)
    }
  }
  const pickDirection = async (d: "forward" | "reverse") => {
    if (d === motor.direction || busy) return
    setBusy(true)
    setError(null)
    if (!(await setDirection(d))) setError("Couldn't change the direction")
    setBusy(false)
  }

  return (
    <div className={cn("rounded-[18px] border-[1.5px] border-border p-4", className)}>
      {motor.supportsSpeed && (
        <div>
          <div className="flex items-baseline justify-between">
            <span className="text-sm font-semibold">Drum speed</span>
            <span className="font-display text-lg font-bold tabular-nums">{draft}%</span>
          </div>
          <Slider
            className="mt-3"
            min={10}
            max={100}
            step={5}
            value={[Math.max(10, draft)]}
            onValueChange={([v]) => {
              setDragging(true)
              setDraft(v)
            }}
            onValueCommit={([v]) => void commitSpeed(v)}
            aria-label="Drum speed"
          />
        </div>
      )}

      {motor.supportsDirection && (
        <div className={cn(motor.supportsSpeed && "mt-4")}>
          <div className="text-sm font-semibold">Direction</div>
          <div className="mt-2 grid grid-cols-2 gap-2">
            {(["forward", "reverse"] as const).map((d) => (
              <button
                key={d}
                type="button"
                disabled={busy}
                onClick={() => void pickDirection(d)}
                className={cn(
                  "flex items-center justify-center gap-2 rounded-xl border-[1.5px] py-2.5 text-sm font-semibold transition-colors",
                  motor.direction === d ? "border-brown bg-brown text-brown-foreground" : "border-tan hover:bg-brown-tint",
                )}
              >
                {d === "forward" ? <RotateCw className="size-4" /> : <RotateCcw className="size-4" />}
                {d === "forward" ? "Forward" : "Reverse"}
              </button>
            ))}
          </div>
          {t.running && <p className="mt-1.5 text-xs text-muted-foreground">The drum slows to a stop before it reverses.</p>}
        </div>
      )}

      {t.running && motor.stopAt && (
        <p className="mt-3 flex items-center gap-1.5 text-[13px] text-muted-foreground tabular-nums">
          <Timer className="size-4" />
          Stops by itself in {fmt(motor.stopAt - now)} (recipe timer)
        </p>
      )}
      {error && <p className="mt-2 text-[13px] font-semibold text-primary">{error}</p>}
    </div>
  )
}
