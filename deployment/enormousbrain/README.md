# Enormous Brain feature

Lil Bot has its own Vercel project, serving `dist/`. The portfolio routes only
`/lil-bot`, `/lil-bot/*`, the homepage HTML and the two Lil Bot feature assets to
that project. Existing portfolio assets, resumes and application routes remain
on the original deployment. No unrelated PDFs are included in the Lil Bot deploy.

`dist/portfolio/index.html` is the current public homepage with the Lil Bot card
and order link added. Its original CSS, scripts and all other assets are served
from the existing Enormous Brain domain. The additional scoped card CSS is
`dist/portfolio/lil-bot-project.css`. The image is `dist/order/radio-concept.png`.

The historical baseline was `dpl_4JKfD5rGgfPYfRTWfyqtkAZrFXJM`. Before editing
the homepage in future, refresh the live source; do not replace it with an older
GitHub copy. `base-files.json` is historical documentation, not a deployment payload.
