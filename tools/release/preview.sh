#!/usr/bin/env bash
# A film's small copy for the review page (tools/release/review-page.py shows video/*-preview.mp4): 1280 x 720,
# a few megabytes. The full film stays beside it for the upload.
#   tools/release/preview.sh artifacts/release/video/harbour.mp4
for film in "$@"; do
	ffmpeg -v error -y -i "$film" -vf scale=1280:720:flags=lanczos -c:v libx264 -preset slow -crf 27 -pix_fmt yuv420p -movflags +faststart "${film%.mp4}-preview.mp4" || exit 1
	ls -la "${film%.mp4}-preview.mp4" | awk '{print $5, $9}'
done
