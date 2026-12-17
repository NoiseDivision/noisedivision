# Noise Division v2.29.2 (website only)

- Site icon for Google and browsers. The icon was written into each page as an inline image, which browsers show but
  Google Search ignores, so search results showed a grey globe. It's now real files at the site root:
  favicon.ico (16/32/48 px), favicon.svg, icon-48/96/192/512.png, apple-touch-icon.png and site.webmanifest,
  linked from every page (build.py's head).
- Every page is rebuilt for the new head (nothing else on them changed).

Push to main only (no plugin changes). Google picks the icon up when it next crawls the home page; that can take
days to a few weeks. Search Console's URL Inspection > Request indexing on https://noisedivision.net/ can speed it up.
