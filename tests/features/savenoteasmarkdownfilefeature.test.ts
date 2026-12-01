// @vitest-environment happy-dom
import { describe, expect, it, vi } from "vitest"
import { createSaveNoteAsMarkdownFileFeature, noteFileName } from "../../src/features/savenoteasmarkdownfilefeature"
import { createNoteStore } from "../../src/features/singlenoteeditorfeature"

const setup = (draft: string, flushed = true, mirrored = true) => {
  const store = createNoteStore()
  store.set({ draft })
  const flush = vi.fn(async () => flushed)
  const mirror = vi.fn(async (_text: string) => mirrored)
  const feature = createSaveNoteAsMarkdownFileFeature({ store, flush, mirror })
  return { feature, store, flush, mirror }
}

describe("SaveNoteAsMarkdownFileFeature", () => {
  it("stores the note, writes its copy into SCRATCHPAD and says so, with no dialog", async () => {
    const { feature, flush, mirror } = setup("Hello")
    await feature.saveMarkdown()
    expect(flush).toHaveBeenCalledTimes(1)
    expect(mirror).toHaveBeenCalledWith("Hello")
    expect(feature.status.textContent).toBe("Saved to Downloads/SCRATCHPAD.")
  })

  it("does nothing for an empty note, so the folder stays tidy", async () => {
    const { feature, flush, mirror } = setup("")
    await feature.saveMarkdown()
    expect(flush).not.toHaveBeenCalled()
    expect(mirror).not.toHaveBeenCalled()
    expect(feature.status.textContent).toBe("")
  })

  it("says nothing when the note or its copy could not be written (their banners say why)", async () => {
    const failedStore = setup("Hello", false)
    await failedStore.feature.saveMarkdown()
    expect(failedStore.mirror).not.toHaveBeenCalled()
    expect(failedStore.feature.status.textContent).toBe("")

    const failedCopy = setup("Hello", true, false)
    await failedCopy.feature.saveMarkdown()
    expect(failedCopy.feature.status.textContent).toBe("")
  })

  it("clears the message once the note changes, and ignores a second press while saving", async () => {
    const { feature, store, flush } = setup("Hello")
    const first = feature.saveMarkdown()
    const second = feature.saveMarkdown()
    await Promise.all([first, second])
    expect(flush).toHaveBeenCalledTimes(1)
    store.set({ draft: "Hello!" })
    expect(feature.status.textContent).toBe("")
  })
})

describe("noteFileName", () => {
  const d = new Date(2026, 10, 14)

  it("uses a plain first line as the slug", () => {
    expect(noteFileName("apikeys", d)).toBe("14-11-2026-apikeys.md")
  })

  it("drops Markdown heading marks, lowercases and joins the words", () => {
    expect(noteFileName("# API keys\nsecond line", d)).toBe("14-11-2026-apikeys.md")
  })

  it("skips blank lines and removes accents", () => {
    expect(noteFileName("\n   \nKljuči za strežnik!\nmore", d)).toBe(
      "14-11-2026-kljucizastreznik.md",
    )
  })

  it("skips a line with no letters or digits", () => {
    expect(noteFileName("---\nTODO: call Ana @ 5pm", d)).toBe("14-11-2026-todocallana5pm.md")
  })

  it("falls back to scratchpad when no line is usable", () => {
    expect(noteFileName("", d)).toBe("14-11-2026-scratchpad.md")
    expect(noteFileName("!!!\n   \n***", d)).toBe("14-11-2026-scratchpad.md")
  })

  it("joins the words first, then cuts the slug to 40 characters", () => {
    expect(noteFileName("a".repeat(60), d)).toBe("14-11-2026-" + "a".repeat(40) + ".md")
    expect(noteFileName("a".repeat(39) + " bcd", d)).toBe("14-11-2026-" + "a".repeat(39) + "b.md")
  })

  it("zero-pads the day and month", () => {
    expect(noteFileName("x", new Date(2027, 0, 5))).toBe("05-01-2027-x.md")
  })

  it("never contains a slash, a space, an upper-case letter or a hyphen outside the date prefix", () => {
    const name = noteFileName("My Notes / Drafts\\ v2", d)
    expect(name).toBe("14-11-2026-mynotesdraftsv2.md")
    expect(name.split("-").length - 1).toBe(3)
  })
})
