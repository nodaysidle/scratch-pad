import type { call as apiCall } from "../api"
import type { createErrorBanner } from "../errors"
import { noteFileName } from "./savenoteasmarkdownfilefeature"

const MIRROR_FAILED = "The copy in Downloads/SCRATCHPAD could not be written."

export interface NoteMirrorDeps {
  call: typeof apiCall
  errors: ReturnType<typeof createErrorBanner>
  now: () => Date
}

/**
 * Keeps this session's note as `dd-mm-yyyy-slug.md` in ~/Downloads/SCRATCHPAD. The date is the day the
 * note was first saved; the slug follows the first line, and Rust renames the file when it changes.
 * A failed copy shows a banner but never fails the save: the note itself is already stored.
 */
export const createNoteMirror = (deps: NoteMirrorDeps) => {
  let day: Date | null = null
  let written: string | null = null
  const mirror = async (text: string): Promise<boolean> => {
    day ??= deps.now()
    try {
      written = await deps.call<string>("mirror_note", {
        name: noteFileName(text, day),
        previous: written,
        text,
      })
      deps.errors.clear(MIRROR_FAILED)
      return true
    } catch {
      deps.errors.show(MIRROR_FAILED)
      return false
    }
  }
  return mirror
}
