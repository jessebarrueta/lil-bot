# Enormous Brain homepage features

The portfolio homepage is served by the **enormousbrain** Vercel project
(`prj_ePYuznZkTT36pUhfj9sbR6Xbup0j`). It is a direct-files deployment, separate
from Lil Bot's project, which serves `dist/`. The homepage proxy to Lil Bot was
disabled during the studio theme refresh. `dist/portfolio/index.html` is a
historical copy; do not use it to replace the live homepage.

The portfolio's project routing rules still forward `/lil-bot/*` and the
existing Lil Bot feature's CSS and image to Lil Bot. All other portfolio pages,
assets, resumes and application routes remain on the enormousbrain deployment.

## Amp Playground feature

`index.html` starts from the exact live homepage at production deployment
`dpl_GKtbEFbxMzZi1LV6f3xyu2oUeAGS`. Its source SHA-1 before this change was
`52d5a6276108874ee1f70d96f74fcda5f56fb8d9`. The only additions relative to that
baseline are the Amp Playground article immediately after Lil Bot and a link
to `/css/amp-project.css`. This preserves the current studio theme, mobile nav
and all existing homepage content.

Deploy this directory's `index.html` as the homepage `index.html` and
`amp-project.css` as `css/amp-project.css`. The CSS is scoped to the new feature
under `.eb-portfolio`; it does not change shared CSS or the Janine page.

The card uses existing assets from `/lil-bot/assets/amp-family.webp` and
`/lil-bot/amps/plugin-alpha/amp-playground-live-alpha5.png`. Its two actions link
to the browser playground and the plug-in alpha's platform downloads.

## Preserve the complete live deployment

Before any deployment, refresh the current production deployment ID, its
complete source file tree, routing version and live homepage. Other sessions
may update this site. Rebase the two additions onto any newer homepage before
publishing, and preserve every other source file by its exact content hash.
Do not deploy this directory by itself: it is only the homepage patch.

The baseline has 196 source files. A candidate that adds this feature should
have 197: the updated homepage, the new scoped stylesheet, and the other 195
files unchanged. The API's source-tree `src/` prefix is not a public URL prefix;
verify the preview's root homepage and asset paths before production.

Keep the current `vercel.json` and all project routing rules unchanged. The
`vercel.json` and `base-files.json` stored in this directory are historical
documentation, not current deployment inputs. Inherit the current deployment's
settings when creating the preview. Verify the homepage on desktop and mobile,
the new links and images, and existing pages before promoting it.
