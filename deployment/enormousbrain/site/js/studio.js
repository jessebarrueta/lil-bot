/* Navigation belongs to this page; the shared Janine/Webflow runtime is untouched. */
(() => {
  const page = document.querySelector('body.eb-portfolio');
  if (!page) return;
  const menu = page.querySelector('.studio-mobile-menu');
  const links = [...page.querySelectorAll('.studio-header a[href^="#"]')];

  function markCurrent(hash) {
    for (const link of links) {
      if (hash && link.hash === hash) link.setAttribute('aria-current', 'location');
      else link.removeAttribute('aria-current');
    }
  }

  for (const link of links) {
    link.addEventListener('click', () => {
      markCurrent(link.hash);
      if (menu?.open) {
        menu.open = false;
        const destination = page.querySelector(link.hash);
        if (destination) {
          destination.setAttribute('tabindex', '-1');
          destination.focus({preventScroll: true});
        }
      }
    });
  }

  page.addEventListener('keydown', (event) => {
    if (event.key === 'Escape' && menu?.open) {
      menu.open = false;
      menu.querySelector('summary').focus();
    }
  });

  page.addEventListener('click', (event) => {
    if (menu?.open && !menu.contains(event.target)) menu.open = false;
  });

  const desktop = window.matchMedia('(min-width: 821px)');
  desktop.addEventListener('change', () => { if (desktop.matches && menu) menu.open = false; });
  window.addEventListener('hashchange', () => markCurrent(window.location.hash));
  markCurrent(window.location.hash);

  // Start from a known image. A hidden portrait has zero dimensions, so it must
  // never be used to calculate gaze coordinates during initial page loading.
  const portrait = page.querySelector('.block.face');
  const tracker = portrait?.querySelector('.face-tracker');
  const face = tracker?.querySelector('.face-image');
  if (!portrait || !tracker || !face) return;
  const base = tracker.dataset.basePath || '/faces/';
  const coordinate = (value) => Number(value).toFixed(1).replace('-', 'm').replace('.', 'p');
  const imageFor = (x, y) => `${base}gaze_px${coordinate(x)}_py${coordinate(y)}_256.webp`;
  const quantize = (value) => Math.round(Math.max(-1, Math.min(1, value)) * 5) * 3;
  face.src = imageFor(0, 0);
  let pendingFrame = 0;
  let pointer = null;

  function updateGaze() {
    pendingFrame = 0;
    if (portrait.classList.contains('main-image') || !pointer) return;
    const box = tracker.getBoundingClientRect();
    if (box.width <= 0 || box.height <= 0) return;
    const x = quantize((pointer.x - box.left - box.width / 2) / (box.width / 2));
    const y = quantize((box.top + box.height / 2 - pointer.y) / (box.height / 2));
    const source = imageFor(x, y);
    if (face.getAttribute('src') !== source) face.src = source;
  }

  function togglePortrait() {
    const showingPhoto = portrait.classList.toggle('main-image');
    portrait.setAttribute('aria-pressed', String(!showingPhoto));
    page.querySelector('.block.block-paddings.profile')?.classList.toggle('tall', showingPhoto);
    if (!showingPhoto) updateGaze();
  }

  portrait.addEventListener('click', togglePortrait);
  portrait.addEventListener('keydown', (event) => {
    if (event.key === 'Enter' || event.key === ' ') {
      event.preventDefault();
      togglePortrait();
    }
  });
  window.addEventListener('pointermove', (event) => {
    pointer = {x: event.clientX, y: event.clientY};
    if (!pendingFrame && !portrait.classList.contains('main-image')) {
      pendingFrame = requestAnimationFrame(updateGaze);
    }
  }, {passive: true});
})();
