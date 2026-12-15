# Noise Division v2.23.0 (website)

## Website: a new home page
- The signal chain under the hero is gone. In its place, the plugins by job: the screen stays put while you scroll through six jobs (Drums, Low end, Heat, Mixing, Loudness, Metering), and inside each job the plugins light up one at a time, with their picture, colour and a one-line description. A bar along the bottom shows the jobs and how far you are; click one to jump there.
- New "Every mode" reel: scrolling down moves a row of the FEVER and SHRAPNEL modes sideways.
- The hero's windows come in one after another and drift apart as you scroll; the headline rises in.
- The plugin cards, the suite, the facts and the donation block slide into place as they come into view; the suite's number counts up. A thin line along the top shows how far down the page you are.
- With "reduce motion" on in the system (or without JavaScript), the home page shows the same content without the motion: the jobs one under another and a swipeable reel.
- The jobs, their text and the reel are set in scripts/site/content.py (JOBS and REEL); the build checks that every plugin is in exactly one job.
- Every page is rebuilt, because site.css and site.js changed.

## After unzipping into the repo
Nothing to delete.
