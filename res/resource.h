/* Resource ids shared by CapGo.rc and the C sources. */
#pragma once

#define IDI_APP 1

#define IDD_SETTINGS 100
#define IDC_TABS 101

#define IDD_PAGE_GENERAL 110
#define IDD_PAGE_CAPTURE 111
#define IDD_PAGE_HOTKEYS 112
#define IDD_PAGE_ABOUT 113

#define IDC_AUTOSTART 120
#define IDC_TRAY 121
#define IDC_INI_PATH 122
#define IDC_OPEN_DIR 123
#define IDC_OPEN_INI 124
#define IDC_DEFAULTS 125 /* every page has its own reset button with this id */
#define IDC_DXGI 126
#define IDC_GDI 127
#define IDC_BUILTIN 128
#define IDC_VERSION 129
#define IDC_HINT 130

#define IDC_HK_FIELD 4000 /* + HK_* - 1 */
#define IDC_HK_CLEAR 150 /* + HK_* - 1 */
#define IDC_HK_STATE 160 /* + HK_* - 1 */
#define IDC_HELPBTN 131
#define IDC_LANG 132 /* the language list, and the labels that get their text from lang_text.h */
#define IDC_LANG_LABEL 133
#define IDC_INI_GROUP 134
#define IDC_PATH_LABEL 135
#define IDC_MODE_LABEL 136
#define IDC_HK_LABEL1 137
#define IDC_HK_LABEL2 138
#define IDC_HK_LABEL3 139
#define IDC_HK_LABEL4 175
#define IDC_HK_LABEL5 149

/* explicit per-row ids (resource scripts cannot do arithmetic reliably) */
#define IDC_HK_FIELD1 4000
#define IDC_HK_FIELD2 4001
#define IDC_HK_FIELD3 4002
#define IDC_HK_FIELD4 4003
#define IDC_HK_FIELD5 4004
#define IDC_HK_FIELD6 4005
#define IDC_HK_FIELD7 4006
#define IDC_HK_FIELD8 4007
#define IDC_HK_FIELD9 4008
#define IDC_HK_FIELD10 4009
#define IDC_HK_FIELD11 4010
#define IDC_HK_FIELD12 4011
#define IDC_HK_FIELD13 4012
#define IDC_HK_FIELD14 4013
#define IDC_HK_CLEAR1 150
#define IDC_HK_CLEAR2 151
#define IDC_HK_CLEAR3 152
#define IDC_HK_CLEAR4 153
#define IDC_HK_CLEAR5 154
#define IDC_HK_CLEAR6 155
#define IDC_HK_CLEAR7 156
#define IDC_HK_CLEAR8 157
#define IDC_HK_CLEAR9 158
#define IDC_HK_STATE1 160
#define IDC_HK_STATE2 161
#define IDC_HK_STATE3 162
#define IDC_HK_STATE4 163
#define IDC_HK_STATE5 164
#define IDC_HK_STATE6 165
#define IDC_HK_STATE7 166
#define IDC_HK_STATE8 167
#define IDC_HK_STATE9 168

#define IDD_SHORTCUTS 170
#define IDC_LIST 171

/* preferences: the update page */
#define IDD_PAGE_UPDATE 180
#define IDC_U_VERSION 181
#define IDC_U_CHECK 182
#define IDC_U_STATUS 183
#define IDC_U_INSTALL 184
#define IDC_U_AUTO 185

/* preferences: the text recognition page */
#define IDD_PAGE_OCR 186
#define IDC_O_STATE 187
#define IDC_O_INSTALL 188
#define IDC_O_REMOVE 189
#define IDC_O_BAR 190
#define IDC_O_STATUS 191
#define IDC_O_MODEL 370
#define IDC_O_SMALL_REMOVE 371

/* preferences, more: ids that are free between the pages above and the installer */
#define IDC_PIN_TOP 192
#define IDC_PROJECT 193 /* the About page: opens the project's page */
#define IDC_HK_LABEL6 194
#define IDC_EXIT_ASK 195
#define IDC_THEME 196
#define IDC_THEME_LABEL 197
#define IDC_SAVE_LABEL 198 /* where files go and how they are named */
#define IDC_SAVE_DIR 199
#define IDC_SAVE_PICK 220
#define IDC_NAME_LABEL 223
#define IDC_NAME 224
#define IDC_ALSO_SAVE 225
#define IDC_PIN_TEXT 226
#define IDC_DETECT_LABEL 227 /* what a capture offers under the mouse */
#define IDC_DETECT 228
#define IDC_HK_FULLSCREEN 229 /* the hotkeys step aside for a full-screen program and for the ones listed */
#define IDC_HK_APPS_LABEL 230
#define IDC_HK_APPS 231
#define IDC_APP_NAME 239 /* the program's name in front of a file's */
#define IDC_OPEN_CAPTURE 240 /* opened by hand: a capture, then quit */
#define IDC_APP_TITLE 241 /* the program's name or the window's title */
#define IDC_TAGLINE 251
#define IDC_HK_LABEL7 252
#define IDC_HK_LABEL8 253
#define IDC_LICENSE 254
#define IDC_DEBUG_LOG 255
#define IDC_OPEN_LOG 256
#define IDC_CLI_CAPTURE 257
#define IDC_SHELF_ENABLED 258
#define IDC_SHELF_AUTO 259
#define IDC_PIN_FRAME 260
#define IDC_REC_DIR_LABEL 172 /* where recordings go */
#define IDC_REC_DIR 173
#define IDC_REC_PICK 174
#define IDC_HK_LABEL9 176

/* the list of programs the hotkeys step aside for (settings.c), and its text */
#define IDD_APPS 115
#define IDD_APPS_TEXT 116
#define IDC_APPS_NEW 232
#define IDC_APPS_EDIT 233
#define IDC_APPS_BROWSE 234
#define IDC_APPS_DELETE 235
#define IDC_APPS_TEXT 236
#define IDC_APPS_TEXT_LABEL 237
#define IDC_APPS_TEXT_EDIT 238

/* the question before a capture is left (main.c) */
#define IDD_LEAVE 114
#define IDC_L_TEXT 221
#define IDC_L_ASK 222

/* the selection's position and size, typed in or picked (main.c) */
#define IDD_SIZE 117
#define IDC_SZ_POS 242
#define IDC_SZ_X 243
#define IDC_SZ_Y 244
#define IDC_SZ_SIZE 245
#define IDC_SZ_W 246
#define IDC_SZ_H 247
#define IDC_SZ_PRESET_LABEL 248
#define IDC_SZ_PRESET 249
#define IDC_SZ_BY 250

/* installer */
#define IDD_SETUP 200
#define IDC_S_TITLE 201
#define IDC_S_SUB 202
#define IDC_S_PATH 203
#define IDC_S_AUTOSTART 204
#define IDC_S_OCR 205
#define IDC_S_BROWSE 206
#define IDR_APP_EXE 210
#define IDR_APP_COM 211

/* Preferences flow layout and themed controls. */
#define PREF_NAV 3100
#define PREF_TITLE 3120
#define PREF_FOLLOW 3122
#define PREF_CUSTOM 3123
#define PREF_REC_APPLY 3124
#define PREF_SCREEN_APPLY 3125
#define PREF_PICK_FMT 3126
#define PREF_APPS_EDIT 3127
#define PREF_APPS_APPLY 3128
#define PREF_LIVE 3129
#define PREF_RECORD_KEYS 3130
#define PREF_PICK_KEYS 3131
#define PREF_TO_BUILTIN 3132
#define PREF_REC_FORMAT 3133
#define PREF_CONFIG_DIR 3134
#define PREF_FPS 3135
#define PREF_QUALITY 3136
#define PREF_RATE_LABEL 3137
#define PREF_RATE 3138
#define PREF_RATE_APPLY 3139
#define PREF_REC_BORDER 3140
#define PREF_AUDIO 3141
#define PREF_COUNTDOWN 3142
#define PREF_CURSOR 3143
#define PREF_CLICK_FX 3144
#define PREF_TOOL_PICK 3145
#define PREF_TOOL_ENABLED 3146
#define PREF_TOOL_UP 3147
#define PREF_TOOL_DOWN 3148
#define PREF_PRIVACY_MODE 3149
#define PREF_TOOL_FOLD 3150
#define PREF_TOOL_LIST 3151
#define PREF_ACTION_LIST 3152
#define PREF_TOOL_PREVIEW 3153
#define PREF_TOOL_TABS 3154
#define PREF_AGENT_PATH 3155
#define PREF_AGENT_PATH_STATE 3156
#define PREF_AGENT_PATH_BTN 3157
#define PREF_AGENT_COPY_TEST 3158
#define PREF_AGENT_INSTALL_ALL 3159
#define PREF_AGENT_COPY_NPX 3160
#define PREF_AGENT_STATUS 3161
#define PREF_AG_SKILL_BASE 3162
#define PREF_AGENT_SKILL_SUMMARY 3170
#define PREF_TR_LIST 3171
#define PREF_TR_ADD_CHAT 3172
#define PREF_TR_ADD_HTTP 3173
#define PREF_TR_ENDPOINT 3174
#define PREF_TR_KEY_STATE 3175
#define PREF_TR_ADV_TOGGLE 3176
#define PREF_TR_STATUS 3177
#define PREF_TR_SRC 3178
#define PREF_TR_DST 3179
#define PREF_TR_KEYS 3180
#define PREF_TR_TYPE_VAL 3181
#define PREF_TR_URL_RO 3182
#define PREF_TR_NOTICE 3183
#define PREF_TR_OPT_HINT 3184
#define PREF_TR_LBL_NAME 3185
#define PREF_TR_LBL_TYPE 3186
#define PREF_TR_LBL_URL 3187
#define PREF_TR_LBL_MODEL 3188
#define PREF_TR_LBL_AUTH 3189
#define PREF_TR_LBL_HEADER 3190
#define PREF_TR_LBL_KEY 3191
#define PREF_TR_LBL_TIMEOUT 3192
#define PREF_TR_LBL_SRC 3193
#define PREF_TR_LBL_DST 3194
#define PREF_SHELF_MAX 3195
#define PREF_SAVE_OPEN 3196
#define PREF_REC_OPEN 3197
#define PREF_BIND 3200
#define PREF_HELP 6000
#define P_HEADING 3500
#define P_GESTURE 3700
#define P_LABEL 3800
#define P_GLOBAL_LABEL 3900
#define P_SAVE_LABEL 3930
#define P_FORMAT_LABEL 3940
#define P_FPS_LABEL 3941
#define P_QUALITY_LABEL 3942
#define P_TOOL_LABEL 3943
#define P_PRIVACY_LABEL 3944
#define P_SHELF_MAX_LABEL 3945

/* Translation windows and the preferences entry. */
#define PREF_TRANSLATE 3950
#define TR_SERVICE 4100
#define TR_SOURCE 4101
#define TR_TARGET 4102
#define TR_INPUT 4103
#define TR_OUTPUT 4104
#define TR_SEND 4105
#define TR_COPY 4106
#define TR_MANAGE 4107
#define TR_STATUS_TEXT 4108
#define TR_NAME 4109
#define TR_TYPE 4110
#define TR_URL 4111
#define TR_MODEL 4112
#define TR_AUTH 4113
#define TR_HEADER 4114
#define TR_KEY 4115
#define TR_TIMEOUT 4116
#define TR_OPTIONS 4117
#define TR_ADD_CHAT 4118
#define TR_ADD_HTTP 4119
#define TR_DUPLICATE 4120
#define TR_DELETE 4121
#define TR_SAVE 4122
#define TR_DEFAULT 4123
#define TR_TEST 4124
#define TR_SWAP 4125
#define TR_CLEAR_KEY 4126
#define TR_LABEL 4200

#define TR_OFFLINE_GET 4301
#define IDR_TRANSLATE_LICENSE 4200
#define IDR_TRANSLATE_NOTICE 4201
#define IDR_LINE2PARA_LICENSE 4202
#define IDR_AGENT_SKILL 4203
