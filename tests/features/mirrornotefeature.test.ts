// @vitest-environment happy-dom
import { describe, expect, it, vi } from "vitest"
import { createErrorBanner } from "../../src/errors"
import { createNoteMirror } from "../../src/features/mirrornotefeature"

describe("NoteMirror", () => {
  it("names the copy dd-mm-yyyy-slug.md from the first save's day and passes back the last name", async () => {
    document.body.innerHTML = `<div id="app"></div>`
    const errors = createErrorBanner(document.querySelector<HTMLElement>("#app")!)
    const call = vi.fn(async (_cmd: string, args?: Record<string, unknown>) => args!.name as string)
    let now = new Date(2026, 11, 1, 23, 59)
    const mirror = createNoteMirror({ call: call as never, errors, now: () => now })

    await mirror("API keys\nsecret")
    now = new Date(2026, 11, 2)
    await mirror("Groceries")

    expect(call.mock.calls.map(c => c[1])).toEqual([
      { name: "01-12-2026-apikeys.md", previous: null, text: "API keys\nsecret" },
      { name: "01-12-2026-groceries.md", previous: "01-12-2026-apikeys.md", text: "Groceries" },
    ])
  })

  it("shows a banner when the copy fails and never throws", async () => {
    document.body.innerHTML = `<div id="app"></div>`
    const errors = createErrorBanner(document.querySelector<HTMLElement>("#app")!)
    const mirror = createNoteMirror({ call: (async () => { throw new Error("x") }) as never, errors, now: () => new Date() })

    await expect(mirror("hi")).resolves.toBe(false)
    expect(document.querySelector(".error-banner p")?.textContent).toBe("The copy in Downloads/SCRATCHPAD could not be written.")
  })
})
