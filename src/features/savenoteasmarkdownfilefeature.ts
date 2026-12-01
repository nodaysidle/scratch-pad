import { button } from "../ui"
import type { createNoteStore } from "./singlenoteeditorfeature"

/** The note's first line with letters or digits, lowercased with its words joined; else scratchpad. */
export const noteSlug = (text: string): string => {
  const slugs = text.split("\n").map(line =>
    line
      .normalize("NFKD")
      .replace(/[\u0300-\u036f]/g, "")
      .toLowerCase()
      .replace(/[^a-z0-9]+/g, "")
      .slice(0, 40),
  )
  return slugs.find(Boolean) ?? "scratchpad"
}

/** The date as dd-mm-yyyy, in local time. */
export const dayStamp = (date: Date): string => {
  const two = (value: number): string => String(value).padStart(2, "0")
  return `${two(date.getDate())}-${two(date.getMonth() + 1)}-${date.getFullYear()}`
}

/** A note's file name in ~/Downloads/SCRATCHPAD: the date, then the slug, such as 14-11-2026-apikeys.md. */
export const noteFileName = (text: string, date: Date): string => `${dayStamp(date)}-${noteSlug(text)}.md`

export interface SaveNoteAsMarkdownFileDeps {
  store: ReturnType<typeof createNoteStore>
  /** Stores the note now; each stored write also rewrites its copy in ~/Downloads/SCRATCHPAD. */
  flush: () => Promise<boolean>
  /** Writes the copy itself, so it is there even when the note was already stored. True when written. */
  mirror: (text: string) => Promise<boolean>
}

export interface SaveNoteAsMarkdownFileFeature {
  button: HTMLButtonElement
  status: HTMLParagraphElement
  saveMarkdown: () => Promise<void>
}

const SAVED = "Saved to Downloads/SCRATCHPAD."

/** Ctrl+Shift+S: saves the note straight into ~/Downloads/SCRATCHPAD, with no dialog. */
export const createSaveNoteAsMarkdownFileFeature = (
  deps: SaveNoteAsMarkdownFileDeps,
): SaveNoteAsMarkdownFileFeature => {
  const statusElement = document.createElement("p")
  statusElement.setAttribute("role", "status")
  statusElement.className = "muted"
  let busy = false
  let savedDraft: string | null = null

  deps.store.subscribe(() => {
    if (statusElement.textContent === SAVED && deps.store.get().draft !== savedDraft) {
      statusElement.textContent = ""
    }
  })

  // Failures show their own banners (the store's or the copy's), so this only reports success.
  const saveMarkdown = async (): Promise<void> => {
    const draft = deps.store.get().draft
    // An empty note has nothing to keep; the folder stays tidy.
    if (busy || draft === "") return
    busy = true
    statusElement.textContent = ""
    try {
      if (!(await deps.flush()) || !(await deps.mirror(draft))) return
      if (deps.store.get().draft === draft) {
        savedDraft = draft
        statusElement.textContent = SAVED
      }
    } finally {
      busy = false
    }
  }

  const actionButton = button("Save to SCRATCHPAD", () => {
    void saveMarkdown()
  })

  return {
    button: actionButton,
    status: statusElement,
    saveMarkdown,
  }
}
