import { audio, load, take } from './sound.js'
import { song } from './content.js'

const lead = .1      // seconds in each file before the loop begins

/** The end of the demo song: a row for each group of tracks, all playing together. */
export function songView(box) {
  const rows = box.querySelector('.rows'), line = box.querySelector('.line'), go = box.querySelector('.go'), where = box.querySelector('output')
  const seconds = song.bars * 4 * 60 / song.bpm, off = new Set(), alone = new Set()
  let sources = null, gains = [], began = 0, from = 0, asked = 0

  const heard = i => alone.size ? alone.has(i) : !off.has(i)
  const now = () => sources ? (audio().context.currentTime - began + from + seconds) % seconds : from

  function mix() {
    song.rows.forEach((_, i) => {
      rows.children[i].classList.toggle('quiet', !heard(i))
      const [mute, solo] = rows.children[i].querySelectorAll('button')
      mute.ariaPressed = off.has(i); solo.ariaPressed = alone.has(i)
      if (gains[i]) gains[i].gain.setTargetAtTime(heard(i) ? 1 : 0, audio().context.currentTime, .012)
    })
  }

  function stop() {
    asked++
    if (sources) { from = now(); sources.forEach(s => s.stop()); sources = null }
    go.ariaLabel = 'Play'; go.querySelector('path').setAttribute('d', 'M7 4.5v15l12-7.5z')
  }

  async function play() {
    const mine = ++asked, { context, out } = audio()
    take(stop)
    go.ariaLabel = 'Stop'; go.querySelector('path').setAttribute('d', 'M7 6h10v12H7z')
    const sounds = await Promise.all(song.rows.map(r => load(r.file)))
    if (mine !== asked) return
    began = context.currentTime + .05
    gains = sounds.map((_, i) => { const g = context.createGain(); g.gain.value = heard(i) ? 1 : 0; g.connect(out); return g })
    sources = sounds.map((buffer, i) => {
      const s = context.createBufferSource()
      s.buffer = buffer; s.loop = true; s.loopStart = lead; s.loopEnd = lead + seconds
      s.connect(gains[i]); s.start(began, lead + from)
      return s
    })
    requestAnimationFrame(follow)
  }

  function place() {
    const t = Math.max(0, now()), width = rows.querySelector('canvas').clientWidth, beat = Math.floor(t * song.bpm / 60 + 1e-6)
    line.style.transform = `translateX(${t / seconds * width}px)`
    where.textContent = `${song.first + Math.floor(beat / 4)}.${beat % 4 + 1}`
  }
  function follow() { place(); if (sources) requestAnimationFrame(follow) }

  function draw(canvas, row) {
    const scale = devicePixelRatio, w = canvas.clientWidth, h = canvas.clientHeight, g = canvas.getContext('2d'), beats = song.bars * 4
    canvas.width = w * scale; canvas.height = h * scale; g.scale(scale, scale)
    for (let bar = 1; bar < song.bars; ++bar) { g.fillStyle = '#e4e9e1'; g.fillRect(Math.round(bar / song.bars * w), 0, 1, h) }
    for (const clip of row.clips) {
      const x = clip.at / beats * w + 1, cw = clip.len / beats * w - 2, low = Math.min(...clip.notes.map(n => n[2])), high = Math.max(...clip.notes.map(n => n[2]))
      g.fillStyle = row.color + '2e'; g.beginPath(); g.roundRect(x, 5, cw, h - 10, 5); g.fill()
      g.fillStyle = row.color
      const one = Math.min(6, (h - 26) / Math.max(3, high - low + 1))
      for (const [at, len, key] of clip.notes)
        g.fillRect(at / beats * w + 1, h - 13 - one - (high === low ? .5 : (key - low) / (high - low)) * (h - 26 - one), Math.max(2.5, len / beats * w - 1.5), Math.max(2, one - .5))
    }
  }

  song.rows.forEach((row, i) => {
    const e = document.createElement('div')
    e.className = 'row'
    e.innerHTML = `<div><b>${row.name}</b><button type="button" aria-label="Switch off ${row.name}">Off</button><button type="button" aria-label="Hear only ${row.name}">Only</button></div><canvas></canvas>`
    const [mute, solo] = e.querySelectorAll('button')
    mute.onclick = () => { off.has(i) ? off.delete(i) : off.add(i); mix() }
    solo.onclick = () => { alone.has(i) ? alone.delete(i) : alone.add(i); mix() }
    e.querySelector('canvas').onclick = ev => {
      const wasOn = sources !== null
      if (wasOn) stop()
      from = Math.floor(ev.offsetX / ev.target.clientWidth * song.bars) * 240 / song.bpm
      wasOn ? play() : place()
    }
    rows.append(e)
  })
  go.onclick = () => go.ariaLabel === 'Play' ? play() : stop()
  new ResizeObserver(() => { song.rows.forEach((r, i) => draw(rows.children[i].querySelector('canvas'), r)); place() }).observe(rows)
  mix()
  return { play }
}
