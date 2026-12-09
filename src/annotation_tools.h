/* Stable annotation IDs shared by configuration, rendering and shortcuts. */
#pragma once

#define T_NONE                       0
#define T_RECT                       1
#define T_ELLIPSE                    2
#define T_LINE                       3
#define T_ARROW                      4
#define T_PEN                        5
#define T_MARKER                     6
#define T_MOSAIC                     7
#define T_TEXT                       8
#define T_NUMBER                     9
#define T_SPOT                       10
#define T_LENS                       11
#define T_LAST                       T_LENS /* the tools are T_RECT .. T_LAST */
#define T_COUNT                      12
/* Annotation-only ID for the area highlighter in the spotlight property bar. */
#define T_HIGHLIGHT                  T_COUNT
