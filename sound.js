// All that is heard goes through here, so that only one thing plays at a time.

let context, out
const kept = new Map()

export function audio() {
  if (!context) {
    context = new AudioContext()
    out = context.createDynamicsCompressor()
    out.threshold.value = -3; out.knee.value = 0; out.ratio.value = 20; out.attack.value = .002; out.release.value = .1
    out.connect(context.destination)
  }
  if (context.state === 'suspended') context.resume()
  return { context, out }
}

export function load(file) {
  if (!kept.has(file)) kept.set(file, fetch(`media/${file}`).then(r => r.arrayBuffer()).then(b => audio().context.decodeAudioData(b)))
  return kept.get(file)
}

let stopLast = null
/** Stops what plays, and remembers how to stop what begins now. */
export function take(stop) {
  const last = stopLast
  stopLast = stop
  if (last && last !== stop) last()
}
