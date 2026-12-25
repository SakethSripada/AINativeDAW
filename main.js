import { audio, load, take } from './sound.js'
import { songView } from './song.js'
import { beatView } from './beat.js'
import { faces } from './content.js'

const $ = (q, from = document) => from.querySelector(q)

songView($('.song'))
beatView($('.beat'))

// The program rises to its full size over the first half screen of scrolling, while the headline leaves
if (!matchMedia('(prefers-reduced-motion: reduce)').matches) {
  const root = document.documentElement.style
  let due = false
  const move = () => {
    due = false
    const way = Math.min(1, Math.max(0, scrollY / (innerHeight * .5)))
    root.setProperty('--rise', (1 - (1 - way) ** 2).toFixed(4))
    root.setProperty('--gone', Math.min(1, scrollY / (innerHeight * .4)).toFixed(4))
  }
  const ask = () => { if (!due) { due = true; requestAnimationFrame(move) } }
  addEventListener('scroll', ask, { passive: true }); addEventListener('resize', ask); move()
}

// The film plays silently while it is in view, and from the beginning once it is asked for with sound.
{
  const video = $('.shot video'), button = $('#playFilm'), still = matchMedia('(prefers-reduced-motion: reduce)').matches
  const label = (text, path) => { $('span', button).textContent = text; $('path', button).setAttribute('d', path); button.classList.toggle('on', !video.muted) }
  const quiet = () => { video.muted = true; label('Play with sound', 'M7 4.5v15l12-7.5z') }
  new IntersectionObserver(([e]) => {
    if (e.isIntersecting && !still) video.play().catch(() => {})
    else if (!e.isIntersecting) { video.pause(); if (!video.muted) take(null) }
  }, { threshold: .1 }).observe(video)
  button.onclick = () => {
    if (!video.muted) return take(null)
    take(quiet)
    video.muted = false; video.currentTime = 0; video.play(); label('Sound off', 'M7 6h10v12H7z')
    video.scrollIntoView({ block: 'center' })
  }
}

/** Plays a sound once or around, and calls `ended` when it is over or something else begins. */
async function sound(file, { loop = false, at = 0, ended }) {
  const { context, out } = audio()
  let source, over = false
  const stop = () => { if (!over) { over = true; source?.stop(); ended() } }
  take(stop)
  const buffer = await load(file)
  if (over) return stop
  source = context.createBufferSource()
  source.buffer = buffer; source.loop = loop; source.connect(out); source.onended = stop
  source.start(0, at)
  return stop
}

for (const f of faces) {
  const b = document.createElement('button')
  b.type = 'button'; b.ariaPressed = false
  b.innerHTML = `<img src="img/${f.id}.webp" width="${f.size[0]}" height="${f.size[1]}" alt="" loading="lazy"><span><svg viewBox="0 0 24 24" aria-hidden="true"><path d="M7 4.5v15l12-7.5z"/></svg><b>${f.name}</b>${f.text}</span>`
  b.onclick = () => {
    if (b.ariaPressed === 'true') return take(null)
    b.ariaPressed = true; $('path', b).setAttribute('d', 'M7 6h10v12H7z')
    sound(`${f.id}.m4a`, { ended: () => { b.ariaPressed = false; $('path', b).setAttribute('d', 'M7 4.5v15l12-7.5z') } })
  }
  $('.faces').append(b)
}
