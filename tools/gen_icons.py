#!/usr/bin/env python3
"""Generate src/icons_data.h from 24x24 Lucide SVG icon definitions (ISC license).

Dev-only offline generator using Python's standard library only.
Usage:
    python tools/gen_icons.py
    python tools/gen_icons.py --svg-dir path/to/lucide/icons
"""
import argparse
import math
import os
import re
import xml.etree.ElementTree as ET

IC_OP_END = 0
IC_OP_POLY = 1
IC_OP_CONVEX = 2
IC_OP_ELLIPSE = 3
IC_OP_DISC = 4
IC_OP_RECT = 5

FLAT_TOL = 0.14
MAX_POLY_PTS = 64


def _mosaic_svg():
    """4x4 alternating mosaic checkerboard within 3..21 (matches Lucide square bounds)."""
    out = []
    step = 4.5
    for i in range(4):
        for j in range(4):
            x = 3.0 + i * step
            y = 3.0 + j * step
            a = 0 if (i + j) % 2 == 0 else 2
            out.append(
                f'<rect data-op="rect" data-alpha="{a}" '
                f'x="{x:.1f}" y="{y:.1f}" width="{step:.1f}" height="{step:.1f}" />'
            )
    return "".join(out)


COPY_SVG = (
    '<rect width="14" height="14" x="8" y="8" rx="2" ry="2" />'
    '<path d="M4 16c-1.1 0-2-.9-2-2V4c0-1.1.9-2 2-2h10c1.1 0 2 .9 2 2" />'
)


# Exact enum order matching src/draw.h (IC_RECT .. IC_HELP, 45 icons).
# Geometry sourced from Lucide Icons (https://lucide.dev, ISC License).
ICONS = [
    ("IC_RECT", "square",
     '<rect width="18" height="18" x="3" y="3" rx="2" />'),
    ("IC_ELLIPSE", "circle",
     '<circle cx="12" cy="12" r="9.5" />'),
    ("IC_LINE", "slash",
     '<line x1="4.5" y1="19.5" x2="19.5" y2="4.5" />'),
    ("IC_ARROW", "move-up-right",
     '<path d="M13 5h6v6" /><path d="M19 5 5 19" />'),
    ("IC_PEN", "pencil",
     '<path d="M21.174 6.812a1 1 0 0 0-3.986-3.987L3.842 16.174a2 2 0 0 0-.5.83l-1.321 4.352a.5.5 0 0 0 .623.622l4.353-1.32a2 2 0 0 0 .83-.497z" />'
     '<path d="m15 5 4 4" />'),
    ("IC_MARKER", "highlighter",
     '<path d="m9 11-6 6v3h9l3-3" />'
     '<path d="m22 12-4.6 4.6a2 2 0 0 1-2.8 0l-5.2-5.2a2 2 0 0 1 0-2.8L14 4" />'),
    ("IC_MOSAIC", "mosaic-4x4", _mosaic_svg()),
    ("IC_TEXT", "type",
     '<path d="M12 4v16" />'
     '<path d="M4 7V5a1 1 0 0 1 1-1h14a1 1 0 0 1 1 1v2" />'
     '<path d="M9 20h6" />'),
    ("IC_NUMBER", "circle-1",
     '<circle cx="12" cy="12" r="9.5" />'
     '<path d="M10.2 9.5 12.2 7.5v9" />'
     '<path d="M10 16.5h4.4" />'),
    ("IC_SPOT", "focus",
     '<circle cx="12" cy="12" r="3.2" />'
     '<path d="M3 7V5a2 2 0 0 1 2-2h2" />'
     '<path d="M17 3h2a2 2 0 0 1 2 2v2" />'
     '<path d="M21 17v2a2 2 0 0 1-2 2h-2" />'
     '<path d="M7 21H5a2 2 0 0 1-2-2v-2" />'),
    ("IC_LENS", "search",
     '<path d="m21 21-4.34-4.34" />'
     '<circle cx="11" cy="11" r="8" />'),
    ("IC_UNDO", "undo-2",
     '<path d="M9 14 4 9l5-5" />'
     '<path d="M4 9h10.5a5.5 5.5 0 0 1 5.5 5.5 5.5 5.5 0 0 1-5.5 5.5H11" />'),
    ("IC_REDO", "redo-2",
     '<path d="m15 14 5-5-5-5" />'
     '<path d="M20 9H9.5A5.5 5.5 0 0 0 4 14.5 5.5 5.5 0 0 0 9.5 20H13" />'),
    ("IC_PIN", "pin",
     '<path d="M12 17v5" />'
     '<path d="M9 10.76a2 2 0 0 1-1.11 1.79l-1.78.9A2 2 0 0 0 5 15.24V16a1 1 0 0 0 1 1h12a1 1 0 0 0 1-1v-.76a2 2 0 0 0-1.11-1.79l-1.78-.9A2 2 0 0 1 15 10.76V7a1 1 0 0 1 1-1 2 2 0 0 0 0-4H8a2 2 0 0 0 0 4 1 1 0 0 1 1 1z" />'),
    ("IC_SAVE", "save",
     '<path d="M15.2 3a2 2 0 0 1 1.4.6l3.8 3.8a2 2 0 0 1 .6 1.4V19a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2V5a2 2 0 0 1 2-2z" />'
     '<path d="M17 21v-7a1 1 0 0 0-1-1H8a1 1 0 0 0-1 1v7" />'
     '<path d="M7 3v4a1 1 0 0 0 1 1h7" />'),
    ("IC_CLOSE", "x",
     '<path d="M18 6 6 18" /><path d="m6 6 12 12" />'),
    ("IC_OK", "copy", COPY_SVG),
    ("IC_OCR", "scan-text",
     '<path d="M3 7V5a2 2 0 0 1 2-2h2" />'
     '<path d="M17 3h2a2 2 0 0 1 2 2v2" />'
     '<path d="M21 17v2a2 2 0 0 1-2 2h-2" />'
     '<path d="M7 21H5a2 2 0 0 1-2-2v-2" />'
     '<path d="M7 8h8" /><path d="M7 12h10" /><path d="M7 16h6" />'),
    ("IC_OCRCOPY", "clipboard-type",
     '<rect width="8" height="4" x="8" y="2" rx="1" ry="1" />'
     '<path d="M16 4h2a2 2 0 0 1 2 2v14a2 2 0 0 1-2 2H6a2 2 0 0 1-2-2V6a2 2 0 0 1 2-2h2" />'
     '<path d="M9 12v-1h6v1" /><path d="M11 17h2" /><path d="M12 11v6" />'),
    ("IC_LONG", "arrow-down-to-line",
     '<path d="M12 17V3" />'
     '<path d="m6 11 6 6 6-6" />'
     '<path d="M19 21H5" />'),
    ("IC_FRONT", "bring-to-front",
     '<rect x="8" y="8" width="8" height="8" rx="2" />'
     '<path d="M4 10a2 2 0 0 1-2-2V4a2 2 0 0 1 2-2h4a2 2 0 0 1 2 2" />'
     '<path d="M14 20a2 2 0 0 0 2 2h4a2 2 0 0 0 2-2v-4a2 2 0 0 0-2-2" />'),
    ("IC_BACK", "send-to-back",
     '<rect x="14" y="14" width="8" height="8" rx="2" />'
     '<rect x="2" y="2" width="8" height="8" rx="2" />'
     '<path d="M7 14v1a2 2 0 0 0 2 2h1" />'
     '<path d="M14 7h1a2 2 0 0 1 2 2v1" />'),
    ("IC_REC", "circle-dot",
     '<circle cx="12" cy="12" r="9.5" />'
     '<circle data-op="disc" cx="12" cy="12" r="3.8" />'),
    ("IC_GIF", "gif",
     '<path data-width="2" d="M8.5 8.5a2 2 0 0 0-2-2h-2a2 2 0 0 0-2 2v7a2 2 0 0 0 2 2h2a2 2 0 0 0 2-2v-3.5H6" />'
     '<path data-width="2" d="M12 6.5v11" />'
     '<path data-width="2" d="M15.5 17.5v-11H21" />'
     '<path data-width="2" d="M15.5 12h4.2" />'),
    ("IC_TRANSLATE", "languages",
     '<path d="m5 8 6 6" /><path d="m4 14 6-6 2-3" />'
     '<path d="M2 5h12" /><path d="M7 2h1" />'
     '<path d="m22 22-5-10-5 10" /><path d="M14 18h6" />'),
    ("IC_PRIVACY", "shield-check",
     '<path d="M20 13c0 5-3.5 7.5-7.66 8.95a1 1 0 0 1-.67-.01C7.5 20.5 4 18 4 13V6a1 1 0 0 1 1-1c2 0 4.5-1.2 6.24-2.72a1.17 1.17 0 0 1 1.52 0C14.51 3.81 17 5 19 5a1 1 0 0 1 1 1z" />'
     '<path d="m9 12 2 2 4-4" />'),
    ("IC_EYEDROPPER", "pipette",
     '<path d="m12 9-8.414 8.414A2 2 0 0 0 3 18.828v1.344a2 2 0 0 1-.586 1.414A2 2 0 0 1 3.828 21h1.344a2 2 0 0 0 1.414-.586L15 12" />'
     '<path d="m18 9 .4.4a1 1 0 1 1-3 3l-3.8-3.8a1 1 0 1 1 3-3l.4.4 3.4-3.4a1 1 0 1 1 3 3z" />'
     '<path d="m2 22 .414-.414" />'),
    ("IC_PLAY", "play",
     '<polygon data-op="convex" points="5.0,5.0 8.0,3.3 20.0,10.3 20.0,13.7 8.0,20.7 5.0,19.0" />'
     '<path d="M5 5a2 2 0 0 1 3.008-1.728l11.997 6.998a2 2 0 0 1 .003 3.458l-12 7A2 2 0 0 1 5 19z" />'),
    ("IC_PAUSE", "pause",
     '<rect data-op="rect" x="5.8" y="4.2" width="3.4" height="15.6" />'
     '<rect data-op="rect" x="14.8" y="4.2" width="3.4" height="15.6" />'
     '<rect x="5" y="3.5" width="5" height="17" rx="1" />'
     '<rect x="14" y="3.5" width="5" height="17" rx="1" />'),
    ("IC_STOP", "square-filled",
     '<rect data-op="rect" x="6.2" y="6.2" width="11.6" height="11.6" />'
     '<rect x="5.5" y="5.5" width="13" height="13" rx="2" />'),
    ("IC_TRASH", "trash-2",
     '<path d="M10 11v6" /><path d="M14 11v6" />'
     '<path d="M19 6v14a2 2 0 0 1-2 2H7a2 2 0 0 1-2-2V6" />'
     '<path d="M3 6h18" />'
     '<path d="M8 6V4a2 2 0 0 1 2-2h4a2 2 0 0 1 2 2v2" />'),
    ("IC_MIC", "mic",
     '<path d="M12 19v3" />'
     '<path d="M19 10v2a7 7 0 0 1-14 0v-2" />'
     '<rect x="9" y="2" width="6" height="13" rx="3" />'),
    ("IC_MIC_OFF", "mic-off",
     '<path d="M12 19v3" />'
     '<path d="M15 9.34V5a3 3 0 0 0-5.68-1.33" />'
     '<path d="M16.95 16.95A7 7 0 0 1 5 12v-2" />'
     '<path d="M18.89 13.23A7 7 0 0 0 19 12v-2" />'
     '<path d="m2 2 20 20" />'
     '<path d="M9 9v3a3 3 0 0 0 5.12 2.12" />'),
    ("IC_VOLUME", "volume-2",
     '<path d="M11 4.702a.705.705 0 0 0-1.203-.498L6.413 7.587A1.4 1.4 0 0 1 5.416 8H3a1 1 0 0 0-1 1v6a1 1 0 0 0 1 1h2.416a1.4 1.4 0 0 1 .997.413l3.383 3.384A.705.705 0 0 0 11 19.298z" />'
     '<path d="M16 9a5 5 0 0 1 0 6" />'
     '<path d="M19.364 18.364a9 9 0 0 0 0-12.728" />'),
    ("IC_VOLUME_OFF", "volume-x",
     '<path d="M11 4.702a.7.7 0 0 0-1.203-.498L6.413 7.587A1.4 1.4 0 0 1 5.416 8H3a1 1 0 0 0-1 1v6a1 1 0 0 0 1 1h2.416a1.4 1.4 0 0 1 .997.413l3.383 3.384A.7.7 0 0 0 11 19.298z" />'
     '<path d="m16.5 14.5 5-5" /><path d="m16.5 9.5 5 5" />'),
    ("IC_CURSOR", "mouse-pointer-2",
     '<path d="M13.97 15.76a3 3 0 0 1 1.8-1.8l5.71-2.08a1 1 0 0 0-.1-1.8l-17-7a1 1 0 0 0-1.3 1.3l7 17a1 1 0 0 0 1.86-.04z" />'),
    ("IC_COPY", "copy", COPY_SVG),
    ("IC_FOLDER", "folder-open",
     '<path d="m6 14 1.5-2.9A2 2 0 0 1 9.24 10H20a2 2 0 0 1 1.94 2.5l-1.54 6a2 2 0 0 1-1.95 1.5H4a2 2 0 0 1-2-2V5a2 2 0 0 1 2-2h3.9a2 2 0 0 1 1.69.9l.81 1.2a2 2 0 0 0 1.67.9H18a2 2 0 0 1 2 2v2" />'),
    ("IC_SLIDERS", "sliders-horizontal",
     '<path d="M10 5H3" /><path d="M12 19H3" /><path d="M14 3v4" />'
     '<path d="M16 17v4" /><path d="M21 12h-9" /><path d="M21 19h-5" />'
     '<path d="M21 5h-7" /><path d="M8 10v4" /><path d="M8 12H3" />'),
    ("IC_CAPTURE", "scan-crosshair",
     '<path d="M3 7V5a2 2 0 0 1 2-2h2" />'
     '<path d="M17 3h2a2 2 0 0 1 2 2v2" />'
     '<path d="M21 17v2a2 2 0 0 1-2 2h-2" />'
     '<path d="M7 21H5a2 2 0 0 1-2-2v-2" />'
     '<path d="M12 9.5v5" /><path d="M9.5 12h5" />'),
    ("IC_VIDEO", "video",
     '<path d="m16 13 5.223 3.482a.5.5 0 0 0 .777-.416V7.87a.5.5 0 0 0-.752-.432L16 10.5" />'
     '<rect x="2" y="6" width="14" height="12" rx="2" />'),
    ("IC_KEYBOARD", "keyboard",
     '<rect width="20" height="16" x="2" y="4" rx="2" />'
     '<path d="M6 8h.4" /><path d="M10 8h.4" /><path d="M14 8h.4" /><path d="M18 8h.4" />'
     '<path d="M8 12h.4" /><path d="M12 12h.4" /><path d="M16 12h.4" />'
     '<path d="M7 16h10" />'),
    ("IC_REFRESH", "refresh-cw",
     '<path d="M3 12a9 9 0 0 1 9-9 9.75 9.75 0 0 1 6.74 2.74L21 8" />'
     '<path d="M21 3v5h-5" />'
     '<path d="M21 12a9 9 0 0 1-9 9 9.75 9.75 0 0 1-6.74-2.74L3 16" />'
     '<path d="M8 16H3v5" />'),
    ("IC_INFO", "info",
     '<circle cx="12" cy="12" r="9.5" />'
     '<path d="M12 16v-4" /><path d="M11.9 8h.2" />'),
    ("IC_HELP", "circle-help",
     '<circle cx="12" cy="12" r="9.5" />'
     '<path d="M9.09 9a3 3 0 0 1 5.83 1c0 2-3 3-3 3" />'
     '<path d="M11.9 17h.2" />'),
    ("IC_AGENT", "bot",
     '<path d="M12 8V4H8" />'
     '<rect width="16" height="12" x="4" y="8" rx="2" />'
     '<path d="M2 14h2" /><path d="M20 14h2" />'
     '<path d="M15 13v2" /><path d="M9 13v2" />'),
    ("IC_AG_AGENTS", "agents-hub",
     '<circle cx="12" cy="4.5" r="2" />'
     '<circle cx="5" cy="18" r="2" />'
     '<circle cx="19" cy="18" r="2" />'
     '<circle cx="12" cy="12" r="2.5" />'
     '<path d="M12 6.5v3" />'
     '<path d="M9.8 13.4 6.6 16.6" />'
     '<path d="M14.2 13.4 17.4 16.6" />'),
    ("IC_AG_CLAUDE", "claude-starburst",
     '<path d="M12 3v6" /><path d="M12 15v6" />'
     '<path d="M3 12h6" /><path d="M15 12h6" />'
     '<path d="m5.6 5.6 4.3 4.3" /><path d="m14.1 14.1 4.3 4.3" />'
     '<path d="m18.4 5.6-4.3 4.3" /><path d="m9.9 14.1-4.3 4.3" />'),
    ("IC_AG_CURSOR", "cursor-cube",
     '<path d="M21 8a2 2 0 0 0-1-1.73l-7-4a2 2 0 0 0-2 0l-7 4A2 2 0 0 0 3 8v8a2 2 0 0 0 1 1.73l7 4a2 2 0 0 0 2 0l7-4A2 2 0 0 0 21 16Z" />'
     '<path d="m3.3 7 8.7 5 8.7-5" /><path d="M12 22V12" />'),
    ("IC_AG_AGY", "antigravity-orbit",
     '<path d="M5.5 19.5 12 4.5l6.5 15" />'
     '<path d="M3.5 14.5C7 17 15 15.5 21 10.5" />'
     '<path d="M8.5 14h5" />'),
    ("IC_AG_CODEX", "codex-code",
     '<rect width="18" height="16" x="3" y="4" rx="2.5" />'
     '<path d="m9.5 9.5-3 2.5 3 2.5" />'
     '<path d="m14.5 9.5 3 2.5-3 2.5" />'),
    ("IC_AG_GROK", "grok-slash",
     '<path d="M18.5 5.5A8.5 8.5 0 1 0 19.8 14" />'
     '<path d="M4.5 19.5 19.5 4.5" />'),
    # Compact service marks for the monochrome preferences list.
    ("IC_TR_GOOGLE", "translate-google",
     '<path d="M18 6a8.3 8.3 0 1 0 2.4 7H13" />'),
    ("IC_TR_BILIBILI", "translate-bilibili",
     '<path d="m7 3 3 3m7-3-3 3" /><rect x="2.5" y="6.5" width="19" height="14" rx="3.5" />'
     '<path d="m6.5 12 2-1m7 0 2 1" /><path d="m10 15 2 1 2-1" />'),
    ("IC_TR_YOUDAO", "translate-youdao",
     '<path d="M3.5 5c1 6 4.4 8.4 9.5 8.4M20 4c-2 5-4.2 8-8 12l-5.5 5" />'),
    ("IC_TR_BAIDU", "translate-baidu",
     '<circle data-op="disc" cx="4.2" cy="10.3" r="2.4" /><circle data-op="disc" cx="9.1" cy="5.8" r="2.6" />'
     '<circle data-op="disc" cx="15.5" cy="5.5" r="2.5" /><circle data-op="disc" cx="20" cy="10.4" r="2.4" />'
     '<polygon data-op="convex" points="4.9,18.1 6,15.6 11,10.6 13,10.6 18,15.6 19,18.1 16,21 8,21" />'),
    ("IC_TR_MICROSOFT", "translate-microsoft",
     '<rect data-op="rect" x="2.5" y="2.5" width="8.5" height="8.5" />'
     '<rect data-op="rect" x="13" y="2.5" width="8.5" height="8.5" />'
     '<rect data-op="rect" x="2.5" y="13" width="8.5" height="8.5" />'
     '<rect data-op="rect" x="13" y="13" width="8.5" height="8.5" />'),
    ("IC_TR_BERGAMOT", "translate-bergamot",
     '<circle cx="11" cy="14" r="7.5" /><path d="M11 6.5C12 2 16 1.8 20 2c-1 4-4.2 5.7-8.2 5" />'
     '<path d="M6.8 14.5a4.5 4.5 0 0 0 3.2 3.8" />'),
    ("IC_SHELF", "pin-shelf",
     '<path d="M3 5h18" />'
     '<path d="M7.5 3.5v3.5" />'
     '<path d="M16.5 3.5v3.5" />'
     '<rect x="4" y="7" width="7" height="9" rx="1.5" />'
     '<rect x="13" y="7" width="7" height="12" rx="1.5" />'),
    ("IC_FOLDER_CLOSED", "folder",
     '<path d="M20 20a2 2 0 0 0 2-2V8a2 2 0 0 0-2-2h-7.9a2 2 0 0 1-1.69-.9L9.6 3.9A2 2 0 0 0 7.93 3H4a2 2 0 0 0-2 2v13a2 2 0 0 0 2 2Z" />'),
    ("IC_FILE", "file-text",
     '<path d="M15 2H6a2 2 0 0 0-2 2v16a2 2 0 0 0 2 2h12a2 2 0 0 0 2-2V7Z" />'
     '<path d="M14 2v4a2 2 0 0 0 2 2h4" />'
     '<path d="M10 9H8" /><path d="M16 13H8" /><path d="M16 17H8" />'),
]


def q10(v):
    return max(0, min(255, int(round(v * 10.0))))


def _pt_line_dist(px, py, ax, ay, bx, by):
    dx, dy = bx - ax, by - ay
    l2 = dx * dx + dy * dy
    if l2 < 1e-12:
        return math.hypot(px - ax, py - ay)
    return abs(dx * (ay - py) - (ax - px) * dy) / math.sqrt(l2)


def flatten_cubic(p0, p1, p2, p3, out, tol=FLAT_TOL, depth=0):
    d1 = _pt_line_dist(p1[0], p1[1], p0[0], p0[1], p3[0], p3[1])
    d2 = _pt_line_dist(p2[0], p2[1], p0[0], p0[1], p3[0], p3[1])
    if max(d1, d2) <= tol or depth >= 6:
        out.append(p3)
        return
    m01 = ((p0[0] + p1[0]) * 0.5, (p0[1] + p1[1]) * 0.5)
    m12 = ((p1[0] + p2[0]) * 0.5, (p1[1] + p2[1]) * 0.5)
    m23 = ((p2[0] + p3[0]) * 0.5, (p2[1] + p3[1]) * 0.5)
    m012 = ((m01[0] + m12[0]) * 0.5, (m01[1] + m12[1]) * 0.5)
    m123 = ((m12[0] + m23[0]) * 0.5, (m12[1] + m23[1]) * 0.5)
    m = ((m012[0] + m123[0]) * 0.5, (m012[1] + m123[1]) * 0.5)
    flatten_cubic(p0, m01, m012, m, out, tol, depth + 1)
    flatten_cubic(m, m123, m23, p3, out, tol, depth + 1)


def flatten_quad(p0, p1, p2, out, tol=FLAT_TOL):
    c1 = (p0[0] + (2.0 / 3.0) * (p1[0] - p0[0]), p0[1] + (2.0 / 3.0) * (p1[1] - p0[1]))
    c2 = (p2[0] + (2.0 / 3.0) * (p1[0] - p2[0]), p2[1] + (2.0 / 3.0) * (p1[1] - p2[1]))
    flatten_cubic(p0, c1, c2, p2, out, tol)


def _vec_angle(ux, uy, vx, vy):
    dot = ux * vx + uy * vy
    mag = math.hypot(ux, uy) * math.hypot(vx, vy)
    if mag < 1e-12:
        return 0.0
    ang = math.acos(max(-1.0, min(1.0, dot / mag)))
    return -ang if (ux * vy - uy * vx) < 0 else ang


def flatten_arc(x1, y1, rx, ry, phi_deg, large_arc, sweep, x2, y2, out, tol=FLAT_TOL):
    if abs(x1 - x2) < 1e-9 and abs(y1 - y2) < 1e-9:
        return
    rx, ry = abs(rx), abs(ry)
    if rx < 1e-9 or ry < 1e-9:
        out.append((x2, y2))
        return
    phi = math.radians(phi_deg % 360.0)
    cp, sp = math.cos(phi), math.sin(phi)
    dx2, dy2 = (x1 - x2) * 0.5, (y1 - y2) * 0.5
    x1p = cp * dx2 + sp * dy2
    y1p = -sp * dx2 + cp * dy2

    lam = (x1p * x1p) / (rx * rx) + (y1p * y1p) / (ry * ry)
    if lam > 1.0:
        s = math.sqrt(lam)
        rx *= s
        ry *= s

    num = max(0.0, rx * rx * ry * ry - rx * rx * y1p * y1p - ry * ry * x1p * x1p)
    den = rx * rx * y1p * y1p + ry * ry * x1p * x1p
    coef = math.sqrt(num / den) if den > 1e-12 else 0.0
    if large_arc == sweep:
        coef = -coef
    cxp = coef * (rx * y1p / ry)
    cyp = coef * (-ry * x1p / rx)
    cx = cp * cxp - sp * cyp + (x1 + x2) * 0.5
    cy = sp * cxp + cp * cyp + (y1 + y2) * 0.5

    t1 = _vec_angle(1.0, 0.0, (x1p - cxp) / rx, (y1p - cyp) / ry)
    dt = _vec_angle((x1p - cxp) / rx, (y1p - cyp) / ry, (-x1p - cxp) / rx, (-y1p - cyp) / ry)
    if not sweep and dt > 0:
        dt -= 2.0 * math.pi
    elif sweep and dt < 0:
        dt += 2.0 * math.pi

    rmax = max(rx, ry)
    if rmax > tol:
        max_step = 2.0 * math.acos(max(-1.0, 1.0 - tol / rmax))
    else:
        max_step = math.pi / 2.0
    steps = max(2, int(math.ceil(abs(dt) / max(0.15, max_step))))
    for i in range(1, steps + 1):
        t = t1 + dt * (i / steps)
        ct, st = math.cos(t), math.sin(t)
        px = cx + cp * (rx * ct) - sp * (ry * st)
        py = cy + sp * (rx * ct) + cp * (ry * st)
        out.append((px, py))


_NUM_RE = re.compile(r"[+-]?(?:\d+\.?\d*|\.\d+)(?:[eE][+-]?\d+)?")


class PathReader:
    def __init__(self, d):
        self.d = d
        self.i = 0
        self.n = len(d)

    def skip_sep(self):
        while self.i < self.n and self.d[self.i] in " \t\r\n,":
            self.i += 1

    def has_more(self):
        self.skip_sep()
        return self.i < self.n

    def peek_cmd(self):
        self.skip_sep()
        if self.i < self.n and self.d[self.i].isalpha():
            return self.d[self.i]
        return None

    def read_cmd(self):
        c = self.peek_cmd()
        if c is not None:
            self.i += 1
        return c

    def read_num(self):
        self.skip_sep()
        m = _NUM_RE.match(self.d, self.i)
        if not m:
            raise ValueError(f"Expected number at {self.i} in {self.d!r}")
        self.i = m.end()
        return float(m.group(0))

    def read_flag(self):
        self.skip_sep()
        if self.i < self.n and self.d[self.i] in "01":
            v = int(self.d[self.i])
            self.i += 1
            return v
        raise ValueError(f"Expected arc flag at {self.i} in {self.d!r}")


def parse_path(d):
    r = PathReader(d)
    subpaths = []
    cur = []
    cx = cy = sx = sy = 0.0
    last_c2 = None
    last_q1 = None
    cmd = None

    while r.has_more():
        nc = r.peek_cmd()
        if nc is not None:
            cmd = r.read_cmd()
        elif cmd is None:
            break
        elif cmd == "M":
            cmd = "L"
        elif cmd == "m":
            cmd = "l"

        if cmd in "Mm":
            if cur:
                subpaths.append(cur)
            x, y = r.read_num(), r.read_num()
            if cmd == "m":
                x += cx
                y += cy
            cx = sx = x
            cy = sy = y
            cur = [(cx, cy)]
            last_c2 = last_q1 = None
        elif cmd in "Ll":
            x, y = r.read_num(), r.read_num()
            if cmd == "l":
                x += cx
                y += cy
            cx, cy = x, y
            cur.append((cx, cy))
            last_c2 = last_q1 = None
        elif cmd in "Hh":
            x = r.read_num()
            cx = cx + x if cmd == "h" else x
            cur.append((cx, cy))
            last_c2 = last_q1 = None
        elif cmd in "Vv":
            y = r.read_num()
            cy = cy + y if cmd == "v" else y
            cur.append((cx, cy))
            last_c2 = last_q1 = None
        elif cmd in "Cc":
            x1, y1 = r.read_num(), r.read_num()
            x2, y2 = r.read_num(), r.read_num()
            x, y = r.read_num(), r.read_num()
            if cmd == "c":
                x1 += cx; y1 += cy; x2 += cx; y2 += cy; x += cx; y += cy
            flatten_cubic((cx, cy), (x1, y1), (x2, y2), (x, y), cur)
            last_c2 = (x2, y2)
            last_q1 = None
            cx, cy = x, y
        elif cmd in "Ss":
            x1, y1 = (2 * cx - last_c2[0], 2 * cy - last_c2[1]) if last_c2 else (cx, cy)
            x2, y2 = r.read_num(), r.read_num()
            x, y = r.read_num(), r.read_num()
            if cmd == "s":
                x2 += cx; y2 += cy; x += cx; y += cy
            flatten_cubic((cx, cy), (x1, y1), (x2, y2), (x, y), cur)
            last_c2 = (x2, y2)
            last_q1 = None
            cx, cy = x, y
        elif cmd in "Qq":
            x1, y1 = r.read_num(), r.read_num()
            x, y = r.read_num(), r.read_num()
            if cmd == "q":
                x1 += cx; y1 += cy; x += cx; y += cy
            flatten_quad((cx, cy), (x1, y1), (x, y), cur)
            last_q1 = (x1, y1)
            last_c2 = None
            cx, cy = x, y
        elif cmd in "Tt":
            x1, y1 = (2 * cx - last_q1[0], 2 * cy - last_q1[1]) if last_q1 else (cx, cy)
            x, y = r.read_num(), r.read_num()
            if cmd == "t":
                x += cx; y += cy
            flatten_quad((cx, cy), (x1, y1), (x, y), cur)
            last_q1 = (x1, y1)
            last_c2 = None
            cx, cy = x, y
        elif cmd in "Aa":
            rx, ry = r.read_num(), r.read_num()
            rot = r.read_num()
            large = r.read_flag()
            sweep = r.read_flag()
            x, y = r.read_num(), r.read_num()
            if cmd == "a":
                x += cx; y += cy
            flatten_arc(cx, cy, rx, ry, rot, large, sweep, x, y, cur)
            cx, cy = x, y
            last_c2 = last_q1 = None
        elif cmd in "Zz":
            if cur and (abs(cx - sx) > 1e-6 or abs(cy - sy) > 1e-6):
                cur.append((sx, sy))
            cx, cy = sx, sy
            last_c2 = last_q1 = None
        else:
            raise ValueError(f"Unsupported SVG command {cmd!r}")

    if cur:
        subpaths.append(cur)
    return subpaths


def rect_to_path(x, y, w, h, rx, ry):
    rx = min(rx, w * 0.5)
    ry = min(ry, h * 0.5)
    if rx <= 1e-6 or ry <= 1e-6:
        return f"M{x} {y}H{x+w}V{y+h}H{x}Z"
    return (
        f"M{x+rx} {y}H{x+w-rx}"
        f"A{rx} {ry} 0 0 1 {x+w} {y+ry}V{y+h-ry}"
        f"A{rx} {ry} 0 0 1 {x+w-rx} {y+h}H{x+rx}"
        f"A{rx} {ry} 0 0 1 {x} {y+h-ry}V{y+ry}"
        f"A{rx} {ry} 0 0 1 {x+rx} {y}Z"
    )


def emit_poly(buf, pts, flags):
    qpts = []
    for px, py in pts:
        qp = (q10(px), q10(py))
        if not qpts or qpts[-1] != qp:
            qpts.append(qp)
    if len(qpts) < 2:
        return
    # Split cleanly if a path ever exceeds MAX_POLY_PTS.
    i = 0
    while i < len(qpts) - 1:
        chunk = qpts[i : i + MAX_POLY_PTS]
        buf.extend([IC_OP_POLY, len(chunk), flags])
        for x, y in chunk:
            buf.extend([x, y])
        if i + MAX_POLY_PTS >= len(qpts):
            break
        i += MAX_POLY_PTS - 1


def compile_svg(svg_body):
    root = ET.fromstring(f'<svg xmlns="http://www.w3.org/2000/svg">{svg_body}</svg>')
    buf = []
    for el in root:
        tag = el.tag.split("}")[-1]
        op_hint = el.attrib.get("data-op", "")
        alpha_idx = int(el.attrib.get("data-alpha", "0")) & 3
        width_idx = int(el.attrib.get("data-width", "0")) & 3
        flags = (alpha_idx << 4) | width_idx

        if tag == "path":
            for sp in parse_path(el.attrib["d"]):
                emit_poly(buf, sp, flags)
        elif tag == "line":
            pts = [
                (float(el.attrib["x1"]), float(el.attrib["y1"])),
                (float(el.attrib["x2"]), float(el.attrib["y2"])),
            ]
            emit_poly(buf, pts, flags)
        elif tag in ("polyline", "polygon"):
            nums = [float(v) for v in _NUM_RE.findall(el.attrib["points"])]
            pts = [(nums[i], nums[i + 1]) for i in range(0, len(nums) - 1, 2)]
            if op_hint == "convex":
                assert 3 <= len(pts) <= 8
                buf.extend([IC_OP_CONVEX, len(pts), flags])
                for px, py in pts:
                    buf.extend([q10(px), q10(py)])
            else:
                if tag == "polygon" and pts:
                    pts.append(pts[0])
                emit_poly(buf, pts, flags)
        elif tag == "rect":
            x = float(el.attrib.get("x", "0"))
            y = float(el.attrib.get("y", "0"))
            w = float(el.attrib["width"])
            h = float(el.attrib["height"])
            if op_hint == "rect":
                buf.extend([IC_OP_RECT, flags, q10(x), q10(y), q10(x + w), q10(y + h)])
            else:
                rx = float(el.attrib.get("rx", el.attrib.get("ry", "0")))
                ry = float(el.attrib.get("ry", el.attrib.get("rx", "0")))
                for sp in parse_path(rect_to_path(x, y, w, h, rx, ry)):
                    emit_poly(buf, sp, flags)
        elif tag == "circle":
            cx = float(el.attrib["cx"])
            cy = float(el.attrib["cy"])
            r = float(el.attrib["r"])
            if op_hint == "disc":
                buf.extend([IC_OP_DISC, flags, q10(cx), q10(cy), q10(r)])
            else:
                buf.extend([IC_OP_ELLIPSE, flags, q10(cx), q10(cy), q10(r), q10(r)])
        elif tag == "ellipse":
            cx = float(el.attrib["cx"])
            cy = float(el.attrib["cy"])
            rx = float(el.attrib["rx"])
            ry = float(el.attrib["ry"])
            buf.extend([IC_OP_ELLIPSE, flags, q10(cx), q10(cy), q10(rx), q10(ry)])
        else:
            raise ValueError(f"Unsupported SVG tag <{tag}>")

    buf.append(IC_OP_END)
    return buf


def main():
    ap = argparse.ArgumentParser(description="Generate src/icons_data.h from Lucide SVGs.")
    ap.add_argument("--svg-dir", help="Optional directory with Lucide <name>.svg overrides")
    ap.add_argument("--out", default=None, help="Output header path (default: src/icons_data.h)")
    args = ap.parse_args()

    repo = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    out_path = args.out or os.path.join(repo, "src", "icons_data.h")

    data = []
    offs = []
    stats = []
    for enum_name, lucide_name, svg_body in ICONS:
        body = svg_body
        if args.svg_dir:
            p = os.path.join(args.svg_dir, lucide_name + ".svg")
            if os.path.isfile(p):
                txt = open(p, encoding="utf-8").read()
                m = re.search(r"<svg[^>]*>(.*)</svg>", txt, re.S)
                if m:
                    body = m.group(1)
        offs.append(len(data))
        prog = compile_svg(body)
        data.extend(prog)
        stats.append((enum_name, lucide_name, len(prog)))

    lines = [
        "/* Generated by tools/gen_icons.py — do not edit by hand.",
        " * Icon geometry adapted from Lucide Icons (https://lucide.dev, ISC License).",
        " * 24x24 grid quantized to 0.1-unit uint8 coordinates (0..240). */",
        "#pragma once",
        "#include <stdint.h>",
        "",
        "enum {",
        f"    IC_OP_END = {IC_OP_END},",
        f"    IC_OP_POLY = {IC_OP_POLY},",
        f"    IC_OP_CONVEX = {IC_OP_CONVEX},",
        f"    IC_OP_ELLIPSE = {IC_OP_ELLIPSE},",
        f"    IC_OP_DISC = {IC_OP_DISC},",
        f"    IC_OP_RECT = {IC_OP_RECT},",
        f"    IC_DATA_COUNT = {len(ICONS)},",
        "};",
        "",
        "static const uint16_t kIconOff[IC_DATA_COUNT] = {",
    ]
    for i in range(0, len(offs), 12):
        row = ", ".join(str(v) for v in offs[i : i + 12])
        lines.append(f"    {row},")
    lines.append("};")
    lines.append("")
    lines.append(f"static const uint8_t kIconData[{len(data)}] = {{")

    for (enum_name, lucide_name, sz), off in zip(stats, offs):
        chunk = data[off : off + sz]
        lines.append(f"    /* {enum_name} ({lucide_name}, {sz} B) */")
        for i in range(0, len(chunk), 16):
            row = ", ".join(str(b) for b in chunk[i : i + 16])
            lines.append(f"    {row},")
    lines.append("};")
    lines.append("")

    with open(out_path, "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(lines))

    print(f"Generated {out_path}: {len(ICONS)} icons, {len(data)} bytes bytecode (+{len(offs)*2} B offsets)")


if __name__ == "__main__":
    main()
