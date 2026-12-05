#!/usr/bin/env python3
"""Renders branding/easymirror-icon.svg into every raster icon the project uses.

  src/app/resources/easymirror.ico      Windows exe / installer (16..256 px, rounded tile)
  src/app/resources/logo.png            in-app logo and window icon (256 px, rounded tile)
  ios-companion/PCMCompanion/Assets.xcassets/AppIcon.appiconset/AppIcon-1024.png
                                        iPhone home-screen icon (full bleed, opaque; iOS rounds it)
  ios-companion/PCMCompanion/Assets.xcassets/Logo.imageset/Logo.png
                                        logo shown inside the iPhone app

Needs Playwright (Chromium) and Pillow:  python tools/render_icons.py
"""
import io
import json
import os
import sys

from PIL import Image
from playwright.sync_api import sync_playwright

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SVG = open(os.path.join(ROOT, "branding", "easymirror-icon.svg"), encoding="utf-8").read()


def render(rounding: int) -> Image.Image:
    svg = SVG.replace('rx="ROUNDING"', f'rx="{rounding}"')
    html = f"<html><body style='margin:0;background:transparent'>{svg}</body></html>"
    with sync_playwright() as p:
        b = p.chromium.launch()
        page = b.new_page(viewport={"width": 1024, "height": 1024}, device_scale_factor=1)
        page.set_content(html)
        png = page.locator("svg").screenshot(omit_background=True)
        b.close()
    return Image.open(io.BytesIO(png)).convert("RGBA")


def main() -> int:
    rounded = render(228)   # Windows 11 style tile
    full = render(0)        # iOS applies its own mask

    res = os.path.join(ROOT, "src", "app", "resources")
    rounded.save(os.path.join(res, "easymirror.ico"),
                 sizes=[(16, 16), (24, 24), (32, 32), (48, 48), (64, 64), (128, 128), (256, 256)])
    rounded.resize((256, 256), Image.LANCZOS).save(os.path.join(res, "logo.png"))

    assets = os.path.join(ROOT, "ios-companion", "PCMCompanion", "Assets.xcassets")
    icon_dir = os.path.join(assets, "AppIcon.appiconset")
    logo_dir = os.path.join(assets, "Logo.imageset")
    for d in (icon_dir, logo_dir):
        os.makedirs(d, exist_ok=True)
    opaque = Image.new("RGB", full.size, (47, 140, 255))
    opaque.paste(full, mask=full.split()[3])
    opaque.save(os.path.join(icon_dir, "AppIcon-1024.png"))
    rounded.resize((360, 360), Image.LANCZOS).save(os.path.join(logo_dir, "Logo.png"))

    with open(os.path.join(assets, "Contents.json"), "w") as f:
        json.dump({"info": {"author": "xcode", "version": 1}}, f, indent=2)
    with open(os.path.join(icon_dir, "Contents.json"), "w") as f:
        json.dump({"images": [{"filename": "AppIcon-1024.png", "idiom": "universal", "platform": "ios",
                               "size": "1024x1024"}],
                   "info": {"author": "xcode", "version": 1}}, f, indent=2)
    with open(os.path.join(logo_dir, "Contents.json"), "w") as f:
        json.dump({"images": [{"filename": "Logo.png", "idiom": "universal", "scale": "3x"}],
                   "info": {"author": "xcode", "version": 1}}, f, indent=2)
    print("icons written")
    return 0


if __name__ == "__main__":
    sys.exit(main())
