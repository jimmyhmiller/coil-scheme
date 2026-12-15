#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"
work=../../../out/js/apps
mkdir -p "$work"
cp -R libraries driver.js package.json package-lock.json orders.js build.cjs measure.js "$work"
cd "$work"
npm ci --no-audit --no-fund --ignore-scripts
node build.cjs
