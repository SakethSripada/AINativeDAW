import { audio, load, take } from './sound.js'
import { drums, beats } from './content.js'

/** A bar of sixteen steps for each drum. A step goes from off to loud to soft and back. */
export function beatView(box) {
  const grid = box.querySelector('.grid'), go = box.querySelector('.go'), tempo = box.querySelector('input'), names = Object.keys(drums)
  const level = { x: 1, o: .45, '.': 0 }, said = { x: 'loud', o: 'soft', '.': 'off' }
  let steps = {}, buffers = {}, timer = null, playing = false, begin = 0, next = 0

  const length = () => 60 / tempo.value / 4

  // Places the steps of the next moments, again and again, so that a change is heard at once
  function ahead() {
    const { context, out } = audio()
    while (begin < context.currentTime + .12) {
      for (const d of names) {
        const loud = level[steps[d][next]]
        if (!loud) continue
        const s = context.createBufferSource(), g = context.createGain()
        s.buffer = buffers[d]; g.gain.value = loud
        s.connect(g).connect(out); s.start(Math.max(begin, context.currentTime))
      }
      const step = next, wait = (begin - context.currentTime) * 1000
      setTimeout(() => { if (timer) light(step) }, Math.max(0, wait))
      begin += length(); next = (next + 1) % 16
    }
  }
  const light = step => { for (const b of grid.querySelectorAll('button')) b.classList.toggle('now', +b.dataset.step === step) }

  function stop() {
    playing = false; clearInterval(timer); timer = null; light(-1)
    go.ariaLabel = 'Play the beat'; go.querySelector('path').setAttribute('d', 'M7 4.5v15l12-7.5z')
  }
  async function play() {
    if (playing) return
    take(stop); playing = true; audio()
    go.ariaLabel = 'Stop the beat'; go.querySelector('path').setAttribute('d', 'M7 6h10v12H7z')
    await Promise.all(names.map(async d => { buffers[d] = await load(`kit/${d}.m4a`) }))
    if (!playing || timer) return
    begin = audio().context.currentTime + .06; next = 0
    timer = setInterval(ahead, 30); ahead()
  }

  async function hear(d, loud) {
    const { context, out } = audio(), s = context.createBufferSource(), g = context.createGain()
    s.buffer = buffers[d] ??= await load(`kit/${d}.m4a`); g.gain.value = loud
    s.connect(g).connect(out); s.start()
  }

  const show = (b, d, i) => { const now = steps[d][i]; b.className = now === '.' ? '' : now === 'x' ? 'on' : 'on soft'; b.ariaLabel = `${drums[d]}, step ${i + 1}, ${said[now]}` }
  // Beats count from 1, a sixteenth is .25
  function write() {
    const at = (d, l) => steps[d].flatMap((s, i) => s === l ? 1 + i / 4 : []).join(' ')
    const lanes = names.flatMap(d => [[d, at(d, 'x')], [`${d}(v45)`, at(d, 'o')]]).filter(l => l[1])
    box.querySelector('code').textContent = lanes.map(l => l.join(': ')).join('; ')
  }

  function set(name) {
    const { bpm, ...lanes } = beats[name]
    steps = Object.fromEntries(names.map(d => [d, [...(lanes[d] ?? '................')]]))
    tempo.value = bpm; tempo.oninput(); write()
    for (const b of grid.querySelectorAll('button')) show(b, b.dataset.drum, +b.dataset.step)
    for (const b of box.querySelectorAll('.tries button')) b.ariaPressed = b.textContent === name
  }

  tempo.oninput = () => { box.querySelector('output').textContent = tempo.value }
  for (const d of names) {
    grid.append(Object.assign(document.createElement('span'), { textContent: drums[d] }))
    for (let i = 0; i < 16; ++i) {
      const b = document.createElement('button')
      b.type = 'button'; b.dataset.drum = d; b.dataset.step = i
      b.onclick = () => {
        steps[d][i] = { '.': 'x', x: 'o', o: '.' }[steps[d][i]]
        show(b, d, i); write()
        if (!timer && steps[d][i] !== '.') hear(d, level[steps[d][i]])
      }
      grid.append(b)
    }
  }
  go.onclick = () => playing ? take(null) : play()
  for (const name in beats) {
    const b = Object.assign(document.createElement('button'), { type: 'button', textContent: name })
    b.onclick = () => { set(name); play() }
    box.querySelector('.tries').append(b)
  }
  set('House')
}
