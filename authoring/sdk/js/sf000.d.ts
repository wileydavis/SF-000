// Type declarations for the SF-000 authoring SDK (Bridge API v1).
// The JSON shapes are specified in schemas/ and docs/authoring/PROTOCOL.md.

export const API_VERSION: 1;

export type ErrorCode =
  | 'UNSUPPORTED_VERSION' | 'UNSUPPORTED_CAPABILITY' | 'INVALID_TARGET' | 'TARGET_CONTEXT_CHANGED'
  | 'NOT_LEARNABLE' | 'MISSING_DEPENDENCY' | 'MISSING_ASSET' | 'IDENTITY_CONFLICT' | 'REVISION_CONFLICT'
  | 'LEASE_EXPIRED' | 'BUSY' | 'QUEUE_FULL' | 'AUDIO_UNAVAILABLE' | 'PERSISTENCE_FAILED'
  | 'UNAUTHORIZED' | 'FORBIDDEN' | 'NOT_FOUND' | 'UNKNOWN';

export class SF000Error extends Error {
  code: ErrorCode;
  path?: string;
  details?: unknown;
  recoverable: boolean;
  status: number;
  /** The whole response body (for save/import: includes the plan). */
  body: any;
}

export type LaneSlug = 'kick' | 'rumble' | 'closed_hat' | 'open_hat' | 'clap' | 'perc' | 'bass' | 'lead' | 'chord' | 'pad' | 'voice';
/** ctl:<control id> | cfg:<place>:<lane|->:<slot>:<id> | step:<lane>:<step>:velocity */
export type TargetId = string;

export interface Scope { lanes: LaneSlug[]; returns: boolean; bus: boolean; master: boolean; }
export interface StackStop { snapshotUid: string; scope?: Scope; takeNotes: boolean; blendInstrument: boolean; name?: string; }
export function scope(lanes: LaneSlug[], parts?: { returns?: boolean; bus?: boolean; master?: boolean }): Scope;
export function stop(snapshotUid: string, opts?: { lanes?: LaneSlug[]; returns?: boolean; bus?: boolean; master?: boolean; takeNotes?: boolean; blendInstrument?: boolean }): StackStop;
export function requestId(): string;

export interface Parameter {
  id: TargetId;
  domain: string;
  owner: { lane?: LaneSlug; model?: string; insert?: number; effect?: string; return?: 'dub' | 'space'; bus?: boolean; master?: string };
  native: Record<string, unknown>;
  label: string; group?: string;
  /** Names for people. place: "7 BASS", "RETURN A", "MASTER". section: what of that place ("EQ", "INSERT 2 DELAY", "CONFIG · MOTION 1"). fullName: place, section and label as one line, unambiguous on its own. */
  place: string; section?: string; fullName: string;
  kind: 'knob' | 'bipolar' | 'list' | 'toggle' | 'hold';
  choices?: string[];
  default: number; value?: number; text?: string; base?: number; motion?: number; macro?: number;
  binding: string;
  available: boolean; unavailableReason?: string;
  can: { write: boolean; macroLearn: boolean; stackMorph: boolean };
  notLearnableReason?: string; alsoOnPanel?: boolean;
  persistence: 'snapshot' | 'module' | 'session';
  timing: 'continuous' | 'continuous.glides' | 'stepped' | 'structural';
}
export interface CatalogLane { slug: LaneSlug; name: string; number: number; pitched: boolean; model: string; models: string[]; inserts: (string | null)[]; binding: string; patternLength: number; playsNotes: boolean; }
export interface Catalog { format: 'sf000.catalog'; version: 1; fingerprint: string; lanes: CatalogLane[]; effects: string[]; modulePositions: any[]; scope: any; stepVelocity: any; limits: any; parameters: Parameter[]; }
export interface CatalogFilter { lane?: LaneSlug; domain?: string; learnable?: boolean; values?: boolean; }

export interface Tie { index: number; target: TargetId; label: string; place: string; section?: string; fullName: string; lane?: LaneSlug; amount: number; base?: number; atFull?: number; clamped?: boolean; reaches?: boolean; binding?: string; }
export interface Macro { fader: number; slot: number; active: boolean; name: string; depth: number; value: number; ties: Tie[]; learning?: boolean; moves?: number; }
export interface ModuleView {
  id: string; name: string;
  faders: { fader: number; activeSlot: number; value: number; slots: (Macro | null)[] }[];
  stacks: { stack: number; position: number; name: string; value: number; stops: StackStop[] }[];
  native: unknown[]; motion: unknown;
}

export interface Audition {
  playing: boolean; route: 'cue' | 'main' | 'none'; audible: boolean; silentBecause?: string; heard: boolean;
  routes: { cue: { available: boolean; is: string }; main: { available: boolean; is: string }; phones: { lit: boolean; is: string } };
  clock: 'main' | 'own'; mainRunning: boolean; tempo: number; sampleRate: number; rigRev: number; heardRev: number; load: number; gaps: number;
  answerMs: { last: number; mean: number; most: number; count: number }; openMs: number;
}
export interface DraftInfo {
  id: string; state: 'preparing' | 'ready' | 'suspended'; reason?: string; rev: number; serverEpoch: string;
  source: { snapshotUid: string; name: string }; module: { id: string; name: string; from: string };
  learning: boolean; learningFader?: number; commands: number; audition: Audition; libraryId: string; lease?: string;
}
export interface CommandAnswer<T = any> { ok: true; changed: boolean; result?: T; rev: number; rigRev: number; heardRev: number; discarded?: boolean; }
export interface RootRef { kind: 'snapshot' | 'macro' | 'stack' | 'palette' | 'module' | 'arrangement' | 'performance'; id: string; }
export interface ImportOptions { onConflict?: 'fail' | 'copy' | 'replace'; expected?: Record<string, number>; }
export interface Diagnostic { code: ErrorCode; message: string; path?: string; details?: unknown; }
export interface Plan { ok: boolean; applied: boolean; persisted?: boolean; errors: Diagnostic[]; warnings: Diagnostic[]; snapshots: { uid: string; name: string; action: string }[]; objects: { kind: string; id: string; name: string; action: string }[]; assets: { file: string; action: string }[]; installed?: any[]; resolved?: any[]; }
export interface SaveAnswer { ok: true; applied: true; persisted: boolean; saved: { snapshotUid?: string; moduleId?: string; moduleRev?: number; macroIds?: string[]; performanceId?: string }; plan: Plan; repeated?: boolean; warning?: string; }
export interface BridgeEvent { type: 'hello' | 'resync' | 'draft.state' | 'draft.changed' | 'learn' | 'audition' | 'library.changed'; seq?: number; draftId?: string; rev?: number; state?: string; [k: string]: any; }
export type ModuleChoice = 'new' | { from: '@chassis' | string; as?: 'copy' | 'same'; name?: string } | { from: 'new'; name?: string };

declare class Gesture<T = any> {
  update(value: number | Record<string, unknown>): Promise<CommandAnswer<T>>;
  end(value: number | Record<string, unknown>): Promise<CommandAnswer<T>>;
}

export class SF000 {
  baseUrl: string; token: string; info: { app: string; build: number; apiVersion: number; serverEpoch: string }; serverEpoch: string;
  static connect(opts?: { baseUrl?: string; secret?: string; fetch?: typeof fetch }): Promise<SF000>;
  request(method: 'GET' | 'POST' | 'DELETE', path: string, body?: unknown, opts?: { lease?: string; raw?: boolean; query?: Record<string, unknown> }): Promise<any>;
  capabilities(): Promise<any>;
  catalog(filter?: CatalogFilter): Promise<Catalog>;
  library(page?: { q?: string; offset?: number; limit?: number }): Promise<any>;
  exportLibrary(roots: RootRef[], opts?: { container?: 'json' }): Promise<any>;
  exportLibrary(roots: RootRef[], opts: { container: 'zip' }): Promise<ArrayBuffer>;
  plan(bundle: object | ArrayBuffer | Blob, options?: ImportOptions): Promise<Plan>;
  importBundle(bundle: object | ArrayBuffer | Blob, options?: ImportOptions, requestId?: string): Promise<Plan>;
  operation(requestId: string): Promise<any>;
  drafts(): Promise<{ active: DraftInfo | null; recoverable: any[] }>;
  openDraft(opts: { snapshotUid: string; module?: ModuleChoice }): Promise<Draft>;
  recoverDraft(id: string): Promise<Draft>;
  attachDraft(): Promise<Draft | null>;
  events(onEvent: (e: BridgeEvent) => void, opts?: { onState?: (s: 'open' | 'closed' | 'unauthorized') => void }): { close(): void };
}

export class Draft {
  id: string; lease: string; rev: number; info: DraftInfo;
  refresh(): Promise<DraftInfo>;
  command<T = any>(op: string, args?: Record<string, unknown>, opts?: { gesture?: { id: string; seq: number; end?: boolean }; expectedRevision?: number }): Promise<CommandAnswer<T>>;
  batch(list: { op: string; args?: Record<string, unknown> }[]): Promise<{ ok: true; results: CommandAnswer[]; atomic: boolean; rev: number }>;
  catalog(filter?: CatalogFilter): Promise<Catalog>;
  getParameter(target: TargetId): Promise<Parameter>;
  getPattern(lane: LaneSlug): Promise<{ lane: LaneSlug; pattern: any; velocity: number[]; played: number[] }>;
  getMacro(fader: number, slot?: number): Promise<Macro>;
  getModule(): Promise<ModuleView>;
  getSnapshots(): Promise<{ uid: string; name: string }[]>;
  setParameter(target: TargetId, value: number | { choice: string | number }, opts?: { binding?: string; outsideLearn?: boolean }): Promise<CommandAnswer<Parameter>>;
  /** step counts from 0 */
  setStepVelocity(lane: LaneSlug, step: number, value: number): Promise<CommandAnswer>;
  setPattern(lane: LaneSlug, pattern: object): Promise<CommandAnswer>;
  turn(target: TargetId, opts?: { binding?: string }): Gesture<Parameter>;
  turnStep(lane: LaneSlug, step: number): Gesture;
  turnFader(fader: number): Gesture;
  turnStackKnob(position: number): Gesture;
  setFader(fader: number, value: number): Promise<CommandAnswer>;
  setStackKnob(position: number, value: number): Promise<CommandAnswer>;
  learnBegin(fader: number, opts?: { slot?: number; mode?: 'new' | 'extend' }): Promise<CommandAnswer<Macro>>;
  learnCapture(): Promise<CommandAnswer<Macro>>;
  learnCancel(): Promise<CommandAnswer>;
  activateMacroSlot(fader: number, slot: number): Promise<CommandAnswer<Macro>>;
  setMacro(fader: number, change: { name?: string; depth?: number }): Promise<CommandAnswer<Macro>>;
  /** shape: how it goes there (FORMAT.md, A shape). Left out, a tie keeps the one it has; null: a straight line. */
  setMacroTie(fader: number, target: TargetId, amount: number, shape?: { in?: [number, number]; from?: number; curve?: 'linear' | 'slow-start' | 'slow-end' | 'smooth' | 'points'; points?: [number, number][] } | null): Promise<CommandAnswer<Macro>>;
  removeMacroTie(fader: number, target: TargetId): Promise<CommandAnswer<Macro>>;
  clearMacro(fader: number): Promise<CommandAnswer<Macro>>;
  addSnapshots(uids: string[]): Promise<CommandAnswer>;
  setStackStops(position: number, stops: StackStop[], opts?: { name?: string }): Promise<CommandAnswer<ModuleView>>;
  audition(change?: { play?: boolean; route?: 'cue' | 'main' | 'none'; restart?: boolean }): Promise<Audition>;
  play(route?: 'cue' | 'main'): Promise<Audition>;
  stop(): Promise<Audition>;
  checkpoint(name: string): Promise<CommandAnswer>;
  restore(name: string): Promise<CommandAnswer>;
  capture(name?: string): Promise<CommandAnswer<{ uid: string; name: string }>>;
  recall(snapshotUid: string, opts?: { scope?: Scope; notes?: boolean }): Promise<CommandAnswer>;
  save(what: { snapshot?: true | { name?: string; asHeard?: boolean }; module?: true | { name?: string }; keepMacros?: (number | { fader: number; name?: string })[]; performance?: { id?: string; name: string; context?: Record<string, unknown>; ext?: Record<string, unknown> }; requestId?: string }): Promise<SaveAnswer>;
  export(opts?: { roots?: RootRef[]; container?: 'json' }): Promise<any>;
  export(opts: { roots?: RootRef[]; container: 'zip' }): Promise<ArrayBuffer>;
  close(opts?: { keep?: boolean }): Promise<any>;
}
