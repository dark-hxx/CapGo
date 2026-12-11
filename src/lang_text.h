/* Every text the user sees, in every language. One row per text:
 *   X(name, 简体中文, 繁體中文, English, 日本語, 한국어, Français, Deutsch, Español)
 * Included several times with different X (lang.h: the numbers S_<name>; lang.c: the
 * texts; lang.inc: the numbers for the assembly). Each program has its own rows:
 * CapGo.com (CONSOLE), the installer (SETUP), CapGo.exe (neither).
 * A row's texts take the same % arguments in the same order. */

#if defined(CONSOLE)

X(HELP,
  "：又快又轻的截图工具\n"
  "\n"
  "  CapGo                     启动（已启动就看状态）\n"
  "  CapGo monitors            列出显示器及其坐标与缩放\n"
  "  CapGo windows [--filter 词] 列出可见窗口及句柄\n"
  "  CapGo capture             开始截图（支持 --full/--window/--rect/--wait/--temp/--out/--max-width/--privacy）\n"
  "  CapGo ocr                 识别文字（支持 --image/--window/--rect/--full/--wait/--tab）\n"
  "  CapGo privacy             隐私自动打码（--image/--full/--window/--rect/--wait/--whole-line/--blur）\n"
  "  CapGo record              屏幕录制 MP4/GIF（--duration 或 --start/--status/--stop）\n"
  "  CapGo annotate            图片自动标注与文字叠加（--image --spec/--ops/--stdin --out）\n"
  "  CapGo scroll              自动滚动长截图（--window/--rect/--full --steps --out）\n"
  "  CapGo clipboard           读取或导出剪贴板图片/文字（--save / --temp / --text）\n"
  "  CapGo pin [图片]          贴到屏幕（支持 --pos / --list / --close）\n"
  "  CapGo pick                打开取色器（加 --wait 取一次颜色即返回）\n"
  "  CapGo ruler               打开屏幕标尺（加 --edge / --hide）\n"
  "  CapGo settings            打开首选项\n"
  "  CapGo update              检查更新（加 --install 安装新版本）\n"
  "  CapGo status              看状态\n"
  "  CapGo quit                退出\n"
  "\n"
  "小提示：\n"
  "  任意命令加 --help 查看详细用法；非持久化命令可加 --once 用完即退出\n"
  "  任何命令加 --json 输出纯 JSON；交互 --wait 命令可加 --timeout <秒>\n"
  "\n"
  "退出码：0 成功，1 失败，2 参数不对，3 没在运行，4 无可用内容，5 热键被占用，6 已取消，7 超时，8 已禁止无交互截屏\n",

  "：又快又輕的截圖工具\n"
  "\n"
  "  CapGo                     啟動（已啟動就看狀態）\n"
  "  CapGo monitors            列出顯示器及其座標與縮放\n"
  "  CapGo windows [--filter 詞] 列出可見視窗及控制代碼\n"
  "  CapGo capture             開始截圖（支援 --full/--window/--rect/--wait/--temp/--out/--max-width/--privacy）\n"
  "  CapGo ocr                 辨識文字（支援 --image/--window/--rect/--full/--wait/--tab）\n"
  "  CapGo privacy             隱私自動打碼（--image/--full/--window/--rect/--wait/--whole-line/--blur）\n"
  "  CapGo record              螢幕錄影 MP4/GIF（--duration 或 --start/--status/--stop）\n"
  "  CapGo annotate            圖片自動標註與文字疊加（--image --spec/--ops/--stdin --out）\n"
  "  CapGo scroll              自動捲動長截圖（--window/--rect/--full --steps --out）\n"
  "  CapGo clipboard           讀取或匯出剪貼簿圖片/文字（--save / --temp / --text）\n"
  "  CapGo pin [圖片]          貼到螢幕（支援 --pos / --list / --close）\n"
  "  CapGo pick                開啟取色器（加 --wait 取一次顏色即返回）\n"
  "  CapGo ruler               開啟螢幕標尺（加 --edge / --hide）\n"
  "  CapGo settings            開啟偏好設定\n"
  "  CapGo update              檢查更新（加 --install 安裝新版本）\n"
  "  CapGo status              看狀態\n"
  "  CapGo quit                結束\n"
  "\n"
  "小提示：\n"
  "  任意指令加 --help 查看詳細用法；單次命令可加 --once 用完即結束\n"
  "  任何指令加 --json 輸出純 JSON；互動 --wait 指令可加 --timeout <秒>\n"
  "\n"
  "結束代碼：0 成功，1 失敗，2 參數不對，3 沒在執行，4 無可用內容，5 快速鍵被佔用，6 已取消，7 逾時，8 已禁止無互動截圖\n",

  ": fast, light screenshots\n"
  "\n"
  "  CapGo                     start (shows status if already running)\n"
  "  CapGo monitors            list displays, geometry and DPI scale\n"
  "  CapGo windows [--filter w] list visible windows and handles\n"
  "  CapGo capture             capture screen/window/region (--full/--window/--rect/--wait/--temp/--out/--privacy)\n"
  "  CapGo ocr                 recognize text (--image/--window/--rect/--full/--wait/--tab)\n"
  "  CapGo privacy             privacy redaction (--image/--full/--window/--rect/--wait/--whole-line/--blur)\n"
  "  CapGo record              record MP4/GIF (--duration or --start/--status/--stop)\n"
  "  CapGo annotate            batch image annotation & text (--image --spec/--ops/--stdin --out)\n"
  "  CapGo scroll              auto-scroll long capture (--window/--rect/--full --steps --out)\n"
  "  CapGo clipboard           inspect or export clipboard (--save / --temp / --text)\n"
  "  CapGo pin [image]         pin image or clipboard (--pos / --list / --close)\n"
  "  CapGo pick                open color picker (--wait returns one picked color)\n"
  "  CapGo ruler               open screen ruler (--edge / --hide)\n"
  "  CapGo settings            open Settings\n"
  "  CapGo update              check updates (--install installs the latest)\n"
  "  CapGo status              show status\n"
  "  CapGo quit                quit\n"
  "\n"
  "Tips:\n"
  "  Run `CapGo <command> --help` for full options; add --once to auto-exit when done\n"
  "  Add --json for structured JSON output; --wait commands accept --timeout <seconds>\n"
  "\n"
  "Exit codes: 0 ok, 1 failed, 2 bad args, 3 not running, 4 empty/nothing, 5 hotkey in use, 6 cancelled, 7 timeout, 8 forbidden\n",

  "：軽くて速いスクリーンショットツール\n"
  "\n"
  "  CapGo                     起動（起動済みなら状態を表示）\n"
  "  CapGo monitors            モニター一覧・座標・倍率を表示\n"
  "  CapGo windows [--filter 語] 表示中のウィンドウ一覧\n"
  "  CapGo capture             キャプチャ（--full/--window/--rect/--wait/--temp/--out/--max-width/--privacy）\n"
  "  CapGo ocr                 文字認識（--image/--window/--rect/--full/--wait/--tab）\n"
  "  CapGo privacy             自動プライバシーマスク（--image/--full/--window/--rect/--wait/--blur）\n"
  "  CapGo record              画面録画 MP4/GIF（--duration または --start/--status/--stop）\n"
  "  CapGo annotate            画像への一括注釈・テキスト追加（--image --spec/--ops/--stdin --out）\n"
  "  CapGo scroll              自動スクロール長画像（--window/--rect/--full --steps --out）\n"
  "  CapGo clipboard           クリップボード確認・保存（--save / --temp / --text）\n"
  "  CapGo pin [画像]          ピン留め（--pos / --list / --close）\n"
  "  CapGo pick                カラーピッカー（--wait で1回取得して終了）\n"
  "  CapGo ruler               画面定規（--edge / --hide）\n"
  "  CapGo settings            設定を開く\n"
  "  CapGo update              更新を確認（--install で適用）\n"
  "  CapGo status              状態を表示\n"
  "  CapGo quit                終了\n"
  "\n"
  "ヒント：\n"
  "  `CapGo <コマンド> --help` で詳細表示。--once で完了後自動終了\n"
  "  --json で JSON 出力。--wait コマンドは --timeout <秒> に対応\n"
  "\n"
  "終了コード：0 成功、1 失敗、2 引数エラー、3 未起動、4 対象なし、5 ホットキー使用中、6 キャンセル、7 タイムアウト、8 禁止\n",

  ": 가볍고 빠른 화면 캡처 도구\n"
  "\n"
  "  CapGo                     시작 (실행 중이면 상태 표시)\n"
  "  CapGo monitors            모니터 목록, 좌표 및 배율 표시\n"
  "  CapGo windows [--filter 어] 보이는 창 및 핸들 목록\n"
  "  CapGo capture             캡처 (--full/--window/--rect/--wait/--temp/--out/--max-width/--privacy)\n"
  "  CapGo ocr                 문자 인식 (--image/--window/--rect/--full/--wait/--tab)\n"
  "  CapGo privacy             개인정보 자동 가리기 (--image/--full/--window/--rect/--wait/--blur)\n"
  "  CapGo record              화면 녹화 MP4/GIF (--duration 또는 --start/--status/--stop)\n"
  "  CapGo annotate            이미지 일괄 주석 및 텍스트 (--image --spec/--ops/--stdin --out)\n"
  "  CapGo scroll              자동 스크롤 긴 캡처 (--window/--rect/--full --steps --out)\n"
  "  CapGo clipboard           클립보드 확인/내보내기 (--save / --temp / --text)\n"
  "  CapGo pin [이미지]        화면에 고정 (--pos / --list / --close)\n"
  "  CapGo pick                색상 추출기 (--wait 로 1회 추출 후 반환)\n"
  "  CapGo ruler               화면 자 (--edge / --hide)\n"
  "  CapGo settings            설정 열기\n"
  "  CapGo update              업데이트 확인 (--install 로 설치)\n"
  "  CapGo status              상태 표시\n"
  "  CapGo quit                종료\n"
  "\n"
  "팁:\n"
  "  `CapGo <명령> --help`로 자세한 옵션 확인, --once로 완료 후 자동 종료\n"
  "  --json으로 JSON 출력, --wait 명령은 --timeout <초> 지원\n"
  "\n"
  "종료 코드: 0 성공, 1 실패, 2 인수 오류, 3 미실행, 4 대상 없음, 5 단축키 사용 중, 6 취소됨, 7 시간 초과, 8 허용 안 됨\n",

  " : des captures d'écran rapides et légères\n"
  "\n"
  "  CapGo                     démarrer (ou afficher l'état si déjà lancé)\n"
  "  CapGo monitors            lister les écrans, positions et mises à l'échelle\n"
  "  CapGo windows [--filter m] lister les fenêtres visibles et leurs handles\n"
  "  CapGo capture             capturer (--full/--window/--rect/--wait/--temp/--out/--max-width/--privacy)\n"
  "  CapGo ocr                 reconnaître le texte (--image/--window/--rect/--full/--wait/--tab)\n"
  "  CapGo privacy             masquage privé auto (--image/--full/--window/--rect/--wait/--blur)\n"
  "  CapGo record              enregistrer MP4/GIF (--duration ou --start/--status/--stop)\n"
  "  CapGo annotate            annotation par lot (--image --spec/--ops/--stdin --out)\n"
  "  CapGo scroll              capture longue auto (--window/--rect/--full --steps --out)\n"
  "  CapGo clipboard           lire ou exporter le presse-papiers (--save / --temp / --text)\n"
  "  CapGo pin [image]         épingler (--pos / --list / --close)\n"
  "  CapGo pick                pipette (--wait renvoie une couleur)\n"
  "  CapGo ruler               règle d'écran (--edge / --hide)\n"
  "  CapGo settings            ouvrir les préférences\n"
  "  CapGo update              chercher une mise à jour (--install l'installe)\n"
  "  CapGo status              afficher l'état\n"
  "  CapGo quit                quitter\n"
  "\n"
  "Astuces :\n"
  "  `CapGo <commande> --help` affiche l'aide détaillée ; --once quitte après exécution\n"
  "  --json renvoie du JSON ; --wait accepte --timeout <secondes>\n"
  "\n"
  "Codes de sortie : 0 succès, 1 échec, 2 arguments invalides, 3 non lancé, 4 vide/introuvable, 5 raccourci pris, 6 annulée, 7 délai dépassé, 8 interdit\n",

  ": schnelles, schlankes Screenshot-Tool\n"
  "\n"
  "  CapGo                     starten (zeigt Status, wenn es schon läuft)\n"
  "  CapGo monitors            Monitore, Position und Skalierung auflisten\n"
  "  CapGo windows [--filter w] sichtbare Fenster und Handles auflisten\n"
  "  CapGo capture             aufnehmen (--full/--window/--rect/--wait/--temp/--out/--max-width/--privacy)\n"
  "  CapGo ocr                 Text erkennen (--image/--window/--rect/--full/--wait/--tab)\n"
  "  CapGo privacy             Datenschutz-Schwärzung (--image/--full/--window/--rect/--wait/--blur)\n"
  "  CapGo record              MP4/GIF aufnehmen (--duration oder --start/--status/--stop)\n"
  "  CapGo annotate            Batch-Anmerkungen & Text (--image --spec/--ops/--stdin --out)\n"
  "  CapGo scroll              Auto-Scroll-Langbild (--window/--rect/--full --steps --out)\n"
  "  CapGo clipboard           Zwischenablage prüfen/speichern (--save / --temp / --text)\n"
  "  CapGo pin [Bild]          anheften (--pos / --list / --close)\n"
  "  CapGo pick                Farbwähler (--wait liefert eine Farbe)\n"
  "  CapGo ruler               Bildschirmlineal (--edge / --hide)\n"
  "  CapGo settings            Einstellungen öffnen\n"
  "  CapGo update              nach Updates suchen (--install installiert)\n"
  "  CapGo status              Status anzeigen\n"
  "  CapGo quit                beenden\n"
  "\n"
  "Tipps:\n"
  "  `CapGo <Befehl> --help` zeigt Optionen; --once beendet nach Abschluss\n"
  "  --json gibt JSON aus; --wait unterstützt --timeout <Sekunden>\n"
  "\n"
  "Exitcodes: 0 ok, 1 Fehler, 2 falsche Argumente, 3 läuft nicht, 4 leer/nichts, 5 Taste belegt, 6 abgebrochen, 7 Zeitlimit, 8 verboten\n",

  ": capturas de pantalla rápidas y ligeras\n"
  "\n"
  "  CapGo                     iniciar (o ver el estado si ya está activo)\n"
  "  CapGo monitors            listar monitores, posición y escala\n"
  "  CapGo windows [--filter p] listar ventanas visibles y sus identificadores\n"
  "  CapGo capture             capturar (--full/--window/--rect/--wait/--temp/--out/--max-width/--privacy)\n"
  "  CapGo ocr                 reconocer texto (--image/--window/--rect/--full/--wait/--tab)\n"
  "  CapGo privacy             censura automática (--image/--full/--window/--rect/--wait/--blur)\n"
  "  CapGo record              grabar MP4/GIF (--duration o --start/--status/--stop)\n"
  "  CapGo annotate            anotación y texto por lotes (--image --spec/--ops/--stdin --out)\n"
  "  CapGo scroll              captura larga automática (--window/--rect/--full --steps --out)\n"
  "  CapGo clipboard           inspeccionar o exportar portapapeles (--save / --temp / --text)\n"
  "  CapGo pin [imagen]        fijar en pantalla (--pos / --list / --close)\n"
  "  CapGo pick                cuentagotas (--wait devuelve un color)\n"
  "  CapGo ruler               regla de pantalla (--edge / --hide)\n"
  "  CapGo settings            abrir ajustes\n"
  "  CapGo update              buscar actualizaciones (--install instala)\n"
  "  CapGo status              ver el estado\n"
  "  CapGo quit                salir\n"
  "\n"
  "Consejos:\n"
  "  `CapGo <comando> --help` muestra sus opciones; --once cierra al terminar\n"
  "  --json devuelve JSON; --wait admite --timeout <segundos>\n"
  "\n"
  "Códigos de salida: 0 ok, 1 error, 2 argumentos incorrectos, 3 no iniciado, 4 vacío/nada, 5 atajo en uso, 6 cancelada, 7 tiempo agotado, 8 prohibido\n")

X(NO_EXE,
  "找不到 CapGo.exe，它必须和 CapGo.com 放在同一个文件夹里\n",
  "找不到 CapGo.exe，它必須和 CapGo.com 放在同一個資料夾裡\n",
  "CapGo.exe not found. It must be in the same folder as CapGo.com\n",
  "CapGo.exe が見つかりません。CapGo.com と同じフォルダーに置いてください\n",
  "CapGo.exe를 찾을 수 없습니다. CapGo.com과 같은 폴더에 있어야 합니다\n",
  "CapGo.exe introuvable. Il doit être dans le même dossier que CapGo.com\n",
  "CapGo.exe nicht gefunden. Es muss im selben Ordner wie CapGo.com liegen\n",
  "No se encuentra CapGo.exe. Debe estar en la misma carpeta que CapGo.com\n")
X(CANNOT_START,
  "无法启动 CapGo.exe\n", "無法啟動 CapGo.exe\n", "Cannot start CapGo.exe\n",
  "CapGo.exe を起動できません\n", "CapGo.exe를 시작할 수 없습니다\n",
  "Impossible de lancer CapGo.exe\n", "CapGo.exe lässt sich nicht starten\n",
  "No se puede iniciar CapGo.exe\n")
X(START_FAILED,
  "CapGo.exe 没有正常启动\n", "CapGo.exe 沒有正常啟動\n", "CapGo.exe did not start properly\n",
  "CapGo.exe が正常に起動しませんでした\n", "CapGo.exe가 제대로 시작되지 않았습니다\n",
  "CapGo.exe n'a pas démarré correctement\n", "CapGo.exe ist nicht richtig gestartet\n",
  "CapGo.exe no se inició correctamente\n")
X(UPD_USAGE,
  "用法：CapGo update [--install] [--json]\n", "用法：CapGo update [--install] [--json]\n",
  "Usage: CapGo update [--install] [--json]\n", "使い方：CapGo update [--install] [--json]\n",
  "사용법: CapGo update [--install] [--json]\n", "Usage : CapGo update [--install] [--json]\n",
  "Aufruf: CapGo update [--install] [--json]\n", "Uso: CapGo update [--install] [--json]\n")
X(DOWNLOADING,
  "正在下载新版本...\n", "正在下載新版本...\n", "Downloading the new version...\n",
  "新バージョンをダウンロード中...\n", "새 버전 다운로드 중...\n",
  "Téléchargement de la nouvelle version...\n", "Neue Version wird heruntergeladen...\n",
  "Descargando la nueva versión...\n")
X(UPDATED,
  "已更新到 %s\n", "已更新到 %s\n", "Updated to %s\n", "%s に更新しました\n", "업데이트 완료: %s\n",
  "Mis à jour vers %s\n", "Auf %s aktualisiert\n", "Actualizado a %s\n")
X(NET_FAILED,
  "检查失败，请检查网络\n", "檢查失敗，請確認網路\n", "Check failed. Is the network up?\n",
  "確認に失敗しました。ネットワークを確認してください\n", "확인 실패. 네트워크를 확인하세요\n",
  "Échec de la recherche. Vérifiez le réseau\n", "Suche fehlgeschlagen. Netzwerk prüfen\n",
  "Error al buscar. Revisa la conexión\n")
X(UPD_FAILED,
  "更新失败，请稍后再试\n", "更新失敗，請稍後再試\n", "Update failed. Try again later\n",
  "更新に失敗しました。後でもう一度お試しください\n", "업데이트 실패. 나중에 다시 시도하세요\n",
  "Échec de la mise à jour. Réessayez plus tard\n", "Update fehlgeschlagen. Später erneut versuchen\n",
  "Error al actualizar. Inténtalo más tarde\n")
X(NEWER,
  "有新版本 %s（现在是 %s），运行 CapGo update --install 安装\n",
  "有新版本 %s（現在是 %s），執行 CapGo update --install 安裝\n",
  "New version %s (this is %s). Run CapGo update --install to install it\n",
  "新バージョン %s があります（現在は %s）。CapGo update --install でインストールできます\n",
  "새 버전 %s (현재 %s). CapGo update --install로 설치하세요\n",
  "Nouvelle version %s (actuelle : %s). Lancez CapGo update --install pour l'installer\n",
  "Neue Version %s (installiert: %s). Mit CapGo update --install installieren\n",
  "Nueva versión %s (actual: %s). Ejecuta CapGo update --install para instalarla\n")
X(NO_RELEASE,
  "还没有发布的版本\n", "還沒有發布的版本\n", "No release yet\n", "まだリリースがありません\n",
  "아직 공개된 버전이 없습니다\n", "Aucune version publiée\n", "Noch keine Version veröffentlicht\n",
  "Aún no hay versiones\n")
X(LATEST,
  "已是最新版本 %s\n", "已是最新版本 %s\n", "%s is the latest version\n", "%s は最新バージョンです\n",
  "최신 버전입니다 (%s)\n", "%s est la dernière version\n", "%s ist die neueste Version\n",
  "%s es la última versión\n")
X(NOT_RUNNING,
  "CapGo 没有在运行\n", "CapGo 沒有在執行\n", "CapGo is not running\n",
  "CapGo は起動していません\n", "CapGo가 실행 중이 아닙니다\n", "CapGo n'est pas lancé\n",
  "CapGo läuft nicht\n", "CapGo no está en ejecución\n")
X(GONE,
  "CapGo 在截图结束前退出了\n", "CapGo 在截圖結束前結束了\n", "CapGo quit before the capture ended\n",
  "キャプチャの終了前に CapGo が終了しました\n", "캡처가 끝나기 전에 CapGo가 종료되었습니다\n",
  "CapGo s'est fermé avant la fin de la capture\n", "CapGo wurde vor dem Ende der Aufnahme beendet\n",
  "CapGo se cerró antes de terminar la captura\n")
X(NO_CONNECT,
  "无法连接 CapGo 后台进程\n", "無法連線到 CapGo 背景處理程序\n",
  "Cannot reach the CapGo background process\n", "CapGo のバックグラウンドプロセスに接続できません\n",
  "CapGo 백그라운드 프로세스에 연결할 수 없습니다\n",
  "Impossible de joindre le processus d'arrière-plan de CapGo\n",
  "Der Hintergrundprozess von CapGo ist nicht erreichbar\n",
  "No se puede conectar con el proceso en segundo plano de CapGo\n")
X(HELP_START,
  "用法：CapGo [start] [--dxgi | --gdi] [--hotkey KEY ...] [--json]\n",
  "用法：CapGo [start] [--dxgi | --gdi] [--hotkey KEY ...] [--json]\n",
  "Usage: CapGo [start] [--dxgi | --gdi] [--hotkey KEY ...] [--json]\n",
  "使い方：CapGo [start] [--dxgi | --gdi] [--hotkey KEY ...] [--json]\n",
  "사용법: CapGo [start] [--dxgi | --gdi] [--hotkey KEY ...] [--json]\n",
  "Usage : CapGo [start] [--dxgi | --gdi] [--hotkey KEY ...] [--json]\n",
  "Aufruf: CapGo [start] [--dxgi | --gdi] [--hotkey KEY ...] [--json]\n",
  "Uso: CapGo [start] [--dxgi | --gdi] [--hotkey KEY ...] [--json]\n")
X(HELP_CAPTURE,
  "用法：CapGo capture [--full [--monitor N] | --window TARGET | --rect X,Y,W,H | --wait [--timeout S]]\n"
  "                    [--out FILE|DIR\\ | --temp] [--clip] [--pin] [--max-width PX]\n"
  "                    [--privacy [--privacy-line] [--blur]] [--once] [--json]\n",
  "用法：CapGo capture [--full [--monitor N] | --window TARGET | --rect X,Y,W,H | --wait [--timeout S]]\n"
  "                    [--out FILE|DIR\\ | --temp] [--clip] [--pin] [--max-width PX]\n"
  "                    [--privacy [--privacy-line] [--blur]] [--once] [--json]\n",
  "Usage: CapGo capture [--full [--monitor N] | --window TARGET | --rect X,Y,W,H | --wait [--timeout S]]\n"
  "                     [--out FILE|DIR\\ | --temp] [--clip] [--pin] [--max-width PX]\n"
  "                     [--privacy [--privacy-line] [--blur]] [--once] [--json]\n",
  "使い方：CapGo capture [--full [--monitor N] | --window TARGET | --rect X,Y,W,H | --wait [--timeout S]]\n"
  "                      [--out FILE|DIR\\ | --temp] [--clip] [--pin] [--max-width PX]\n"
  "                      [--privacy [--privacy-line] [--blur]] [--once] [--json]\n",
  "사용법: CapGo capture [--full [--monitor N] | --window TARGET | --rect X,Y,W,H | --wait [--timeout S]]\n"
  "                      [--out FILE|DIR\\ | --temp] [--clip] [--pin] [--max-width PX]\n"
  "                      [--privacy [--privacy-line] [--blur]] [--once] [--json]\n",
  "Usage : CapGo capture [--full [--monitor N] | --window TARGET | --rect X,Y,W,H | --wait [--timeout S]]\n"
  "                      [--out FILE|DIR\\ | --temp] [--clip] [--pin] [--max-width PX]\n"
  "                      [--privacy [--privacy-line] [--blur]] [--once] [--json]\n",
  "Aufruf: CapGo capture [--full [--monitor N] | --window TARGET | --rect X,Y,W,H | --wait [--timeout S]]\n"
  "                      [--out FILE|DIR\\ | --temp] [--clip] [--pin] [--max-width PX]\n"
  "                      [--privacy [--privacy-line] [--blur]] [--once] [--json]\n",
  "Uso: CapGo capture [--full [--monitor N] | --window TARGET | --rect X,Y,W,H | --wait [--timeout S]]\n"
  "                   [--out FILE|DIR\\ | --temp] [--clip] [--pin] [--max-width PX]\n"
  "                   [--privacy [--privacy-line] [--blur]] [--once] [--json]\n")
X(HELP_OCR,
  "用法：CapGo ocr [--copy]\n"
  "      CapGo ocr (--image FILE | --full [--monitor N] | --window TARGET | --rect X,Y,W,H | --wait [--timeout S])\n"
  "                [--tab] [--once] [--json]\n",
  "用法：CapGo ocr [--copy]\n"
  "      CapGo ocr (--image FILE | --full [--monitor N] | --window TARGET | --rect X,Y,W,H | --wait [--timeout S])\n"
  "                [--tab] [--once] [--json]\n",
  "Usage: CapGo ocr [--copy]\n"
  "       CapGo ocr (--image FILE | --full [--monitor N] | --window TARGET | --rect X,Y,W,H | --wait [--timeout S])\n"
  "                 [--tab] [--once] [--json]\n",
  "使い方：CapGo ocr [--copy]\n"
  "        CapGo ocr (--image FILE | --full [--monitor N] | --window TARGET | --rect X,Y,W,H | --wait [--timeout S])\n"
  "                  [--tab] [--once] [--json]\n",
  "사용법: CapGo ocr [--copy]\n"
  "        CapGo ocr (--image FILE | --full [--monitor N] | --window TARGET | --rect X,Y,W,H | --wait [--timeout S])\n"
  "                  [--tab] [--once] [--json]\n",
  "Usage : CapGo ocr [--copy]\n"
  "        CapGo ocr (--image FILE | --full [--monitor N] | --window TARGET | --rect X,Y,W,H | --wait [--timeout S])\n"
  "                  [--tab] [--once] [--json]\n",
  "Aufruf: CapGo ocr [--copy]\n"
  "        CapGo ocr (--image FILE | --full [--monitor N] | --window TARGET | --rect X,Y,W,H | --wait [--timeout S])\n"
  "                  [--tab] [--once] [--json]\n",
  "Uso: CapGo ocr [--copy]\n"
  "     CapGo ocr (--image FILE | --full [--monitor N] | --window TARGET | --rect X,Y,W,H | --wait [--timeout S])\n"
  "               [--tab] [--once] [--json]\n")
X(HELP_MONITORS,
  "用法：CapGo monitors [--json]\n", "用法：CapGo monitors [--json]\n",
  "Usage: CapGo monitors [--json]\n", "使い方：CapGo monitors [--json]\n",
  "사용법: CapGo monitors [--json]\n", "Usage : CapGo monitors [--json]\n",
  "Aufruf: CapGo monitors [--json]\n", "Uso: CapGo monitors [--json]\n")
X(HELP_WINDOWS,
  "用法：CapGo windows [--filter 关键词] [--json]\n", "用法：CapGo windows [--filter 關鍵詞] [--json]\n",
  "Usage: CapGo windows [--filter keyword] [--json]\n", "使い方：CapGo windows [--filter キーワード] [--json]\n",
  "사용법: CapGo windows [--filter 키워드] [--json]\n", "Usage : CapGo windows [--filter mot-clé] [--json]\n",
  "Aufruf: CapGo windows [--filter Suchwort] [--json]\n", "Uso: CapGo windows [--filter palabra] [--json]\n")
X(HELP_CLIPBOARD,
  "用法：CapGo clipboard [--save FILE|DIR\\ | --temp | --text] [--once] [--json]\n",
  "用法：CapGo clipboard [--save FILE|DIR\\ | --temp | --text] [--once] [--json]\n",
  "Usage: CapGo clipboard [--save FILE|DIR\\ | --temp | --text] [--once] [--json]\n",
  "使い方：CapGo clipboard [--save FILE|DIR\\ | --temp | --text] [--once] [--json]\n",
  "사용법: CapGo clipboard [--save FILE|DIR\\ | --temp | --text] [--once] [--json]\n",
  "Usage : CapGo clipboard [--save FILE|DIR\\ | --temp | --text] [--once] [--json]\n",
  "Aufruf: CapGo clipboard [--save FILE|DIR\\ | --temp | --text] [--once] [--json]\n",
  "Uso: CapGo clipboard [--save FILE|DIR\\ | --temp | --text] [--once] [--json]\n")
X(HELP_PIN,
  "用法：CapGo pin [FILE] [--pos X,Y] [--once] [--json]\n"
  "      CapGo pin --list [--json]\n"
  "      CapGo pin --close <ID|all> [--json]\n",
  "用法：CapGo pin [FILE] [--pos X,Y] [--once] [--json]\n"
  "      CapGo pin --list [--json]\n"
  "      CapGo pin --close <ID|all> [--json]\n",
  "Usage: CapGo pin [FILE] [--pos X,Y] [--once] [--json]\n"
  "       CapGo pin --list [--json]\n"
  "       CapGo pin --close <ID|all> [--json]\n",
  "使い方：CapGo pin [FILE] [--pos X,Y] [--once] [--json]\n"
  "        CapGo pin --list [--json]\n"
  "        CapGo pin --close <ID|all> [--json]\n",
  "사용법: CapGo pin [FILE] [--pos X,Y] [--once] [--json]\n"
  "        CapGo pin --list [--json]\n"
  "        CapGo pin --close <ID|all> [--json]\n",
  "Usage : CapGo pin [FILE] [--pos X,Y] [--once] [--json]\n"
  "        CapGo pin --list [--json]\n"
  "        CapGo pin --close <ID|all> [--json]\n",
  "Aufruf: CapGo pin [FILE] [--pos X,Y] [--once] [--json]\n"
  "        CapGo pin --list [--json]\n"
  "        CapGo pin --close <ID|all> [--json]\n",
  "Uso: CapGo pin [FILE] [--pos X,Y] [--once] [--json]\n"
  "     CapGo pin --list [--json]\n"
  "     CapGo pin --close <ID|all> [--json]\n")
X(HELP_PICK,
  "用法：CapGo pick [--wait [--timeout S]] [--once] [--json]\n",
  "用法：CapGo pick [--wait [--timeout S]] [--once] [--json]\n",
  "Usage: CapGo pick [--wait [--timeout S]] [--once] [--json]\n",
  "使い方：CapGo pick [--wait [--timeout S]] [--once] [--json]\n",
  "사용법: CapGo pick [--wait [--timeout S]] [--once] [--json]\n",
  "Usage : CapGo pick [--wait [--timeout S]] [--once] [--json]\n",
  "Aufruf: CapGo pick [--wait [--timeout S]] [--once] [--json]\n",
  "Uso: CapGo pick [--wait [--timeout S]] [--once] [--json]\n")
X(HELP_RULER,
  "用法：CapGo ruler [--edge | --hide | --cross | --cross-hide]\n",
  "用法：CapGo ruler [--edge | --hide | --cross | --cross-hide]\n",
  "Usage: CapGo ruler [--edge | --hide | --cross | --cross-hide]\n",
  "使い方：CapGo ruler [--edge | --hide | --cross | --cross-hide]\n",
  "사용법: CapGo ruler [--edge | --hide | --cross | --cross-hide]\n",
  "Usage : CapGo ruler [--edge | --hide | --cross | --cross-hide]\n",
  "Aufruf: CapGo ruler [--edge | --hide | --cross | --cross-hide]\n",
  "Uso: CapGo ruler [--edge | --hide | --cross | --cross-hide]\n")
X(HELP_STATUS,
  "用法：CapGo status [--json]\n", "用法：CapGo status [--json]\n",
  "Usage: CapGo status [--json]\n", "使い方：CapGo status [--json]\n",
  "사용법: CapGo status [--json]\n", "Usage : CapGo status [--json]\n",
  "Aufruf: CapGo status [--json]\n", "Uso: CapGo status [--json]\n")
X(HELP_SETTINGS,
  "用法：CapGo settings [general|capture|toolbar|pin|record|picker|ocr|translate|agent|hotkeys|update|about]\n",
  "用法：CapGo settings [general|capture|toolbar|pin|record|picker|ocr|translate|agent|hotkeys|update|about]\n",
  "Usage: CapGo settings [general|capture|toolbar|pin|record|picker|ocr|translate|agent|hotkeys|update|about]\n",
  "使い方：CapGo settings [general|capture|toolbar|pin|record|picker|ocr|translate|agent|hotkeys|update|about]\n",
  "사용법: CapGo settings [general|capture|toolbar|pin|record|picker|ocr|translate|agent|hotkeys|update|about]\n",
  "Usage : CapGo settings [general|capture|toolbar|pin|record|picker|ocr|translate|agent|hotkeys|update|about]\n",
  "Aufruf: CapGo settings [general|capture|toolbar|pin|record|picker|ocr|translate|agent|hotkeys|update|about]\n",
  "Uso: CapGo settings [general|capture|toolbar|pin|record|picker|ocr|translate|agent|hotkeys|update|about]\n")
X(HELP_QUIT,
  "用法：CapGo quit [--json]\n", "用法：CapGo quit [--json]\n",
  "Usage: CapGo quit [--json]\n", "使い方：CapGo quit [--json]\n",
  "사용법: CapGo quit [--json]\n", "Usage : CapGo quit [--json]\n",
  "Aufruf: CapGo quit [--json]\n", "Uso: CapGo quit [--json]\n")
X(HELP_PRIVACY,
  "用法：CapGo privacy (--image FILE | --full [--monitor N] | --window TARGET | --rect X,Y,W,H | --wait [--timeout S])\n"
  "                    [--out FILE|DIR\\ | --temp] [--whole-line] [--blur] [--once] [--json]\n",
  "用法：CapGo privacy (--image FILE | --full [--monitor N] | --window TARGET | --rect X,Y,W,H | --wait [--timeout S])\n"
  "                    [--out FILE|DIR\\ | --temp] [--whole-line] [--blur] [--once] [--json]\n",
  "Usage: CapGo privacy (--image FILE | --full [--monitor N] | --window TARGET | --rect X,Y,W,H | --wait [--timeout S])\n"
  "                     [--out FILE|DIR\\ | --temp] [--whole-line] [--blur] [--once] [--json]\n",
  "使い方：CapGo privacy (--image FILE | --full [--monitor N] | --window TARGET | --rect X,Y,W,H | --wait [--timeout S])\n"
  "                      [--out FILE|DIR\\ | --temp] [--whole-line] [--blur] [--once] [--json]\n",
  "사용법: CapGo privacy (--image FILE | --full [--monitor N] | --window TARGET | --rect X,Y,W,H | --wait [--timeout S])\n"
  "                      [--out FILE|DIR\\ | --temp] [--whole-line] [--blur] [--once] [--json]\n",
  "Usage : CapGo privacy (--image FILE | --full [--monitor N] | --window TARGET | --rect X,Y,W,H | --wait [--timeout S])\n"
  "                      [--out FILE|DIR\\ | --temp] [--whole-line] [--blur] [--once] [--json]\n",
  "Aufruf: CapGo privacy (--image FILE | --full [--monitor N] | --window TARGET | --rect X,Y,W,H | --wait [--timeout S])\n"
  "                      [--out FILE|DIR\\ | --temp] [--whole-line] [--blur] [--once] [--json]\n",
  "Uso: CapGo privacy (--image FILE | --full [--monitor N] | --window TARGET | --rect X,Y,W,H | --wait [--timeout S])\n"
  "                   [--out FILE|DIR\\ | --temp] [--whole-line] [--blur] [--once] [--json]\n")
X(HELP_RECORD,
  "用法：CapGo record [--full [--monitor N] | --window TARGET | --rect X,Y,W,H]\n"
  "                   --duration S [--format mp4|gif] [--fps N] [--audio off|sys|mic|both]\n"
  "                   [--cursor | --no-cursor] [--click-fx] [--out FILE|DIR\\ | --temp] [--json]\n"
  "      CapGo record --start [--full [--monitor N] | --window TARGET | --rect X,Y,W,H]\n"
  "                   [--duration S] [--format mp4|gif] [--fps N] [--audio off|sys|mic|both]\n"
  "                   [--cursor | --no-cursor] [--click-fx] [--out FILE|DIR\\ | --temp] [--json]\n"
  "      CapGo record (--status | --stop) [--json]\n",
  "用法：CapGo record [--full [--monitor N] | --window TARGET | --rect X,Y,W,H]\n"
  "                   --duration S [--format mp4|gif] [--fps N] [--audio off|sys|mic|both]\n"
  "                   [--cursor | --no-cursor] [--click-fx] [--out FILE|DIR\\ | --temp] [--json]\n"
  "      CapGo record --start [--full [--monitor N] | --window TARGET | --rect X,Y,W,H]\n"
  "                   [--duration S] [--format mp4|gif] [--fps N] [--audio off|sys|mic|both]\n"
  "                   [--cursor | --no-cursor] [--click-fx] [--out FILE|DIR\\ | --temp] [--json]\n"
  "      CapGo record (--status | --stop) [--json]\n",
  "Usage: CapGo record [--full [--monitor N] | --window TARGET | --rect X,Y,W,H]\n"
  "                    --duration S [--format mp4|gif] [--fps N] [--audio off|sys|mic|both]\n"
  "                    [--cursor | --no-cursor] [--click-fx] [--out FILE|DIR\\ | --temp] [--json]\n"
  "       CapGo record --start [--full [--monitor N] | --window TARGET | --rect X,Y,W,H]\n"
  "                    [--duration S] [--format mp4|gif] [--fps N] [--audio off|sys|mic|both]\n"
  "                    [--cursor | --no-cursor] [--click-fx] [--out FILE|DIR\\ | --temp] [--json]\n"
  "       CapGo record (--status | --stop) [--json]\n",
  "使い方：CapGo record [--full [--monitor N] | --window TARGET | --rect X,Y,W,H]\n"
  "                     --duration S [--format mp4|gif] [--fps N] [--audio off|sys|mic|both]\n"
  "                     [--cursor | --no-cursor] [--click-fx] [--out FILE|DIR\\ | --temp] [--json]\n"
  "        CapGo record --start [--full [--monitor N] | --window TARGET | --rect X,Y,W,H]\n"
  "                     [--duration S] [--format mp4|gif] [--fps N] [--audio off|sys|mic|both]\n"
  "                     [--cursor | --no-cursor] [--click-fx] [--out FILE|DIR\\ | --temp] [--json]\n"
  "        CapGo record (--status | --stop) [--json]\n",
  "사용법: CapGo record [--full [--monitor N] | --window TARGET | --rect X,Y,W,H]\n"
  "                     --duration S [--format mp4|gif] [--fps N] [--audio off|sys|mic|both]\n"
  "                     [--cursor | --no-cursor] [--click-fx] [--out FILE|DIR\\ | --temp] [--json]\n"
  "        CapGo record --start [--full [--monitor N] | --window TARGET | --rect X,Y,W,H]\n"
  "                     [--duration S] [--format mp4|gif] [--fps N] [--audio off|sys|mic|both]\n"
  "                     [--cursor | --no-cursor] [--click-fx] [--out FILE|DIR\\ | --temp] [--json]\n"
  "        CapGo record (--status | --stop) [--json]\n",
  "Usage : CapGo record [--full [--monitor N] | --window TARGET | --rect X,Y,W,H]\n"
  "                     --duration S [--format mp4|gif] [--fps N] [--audio off|sys|mic|both]\n"
  "                     [--cursor | --no-cursor] [--click-fx] [--out FILE|DIR\\ | --temp] [--json]\n"
  "        CapGo record --start [--full [--monitor N] | --window TARGET | --rect X,Y,W,H]\n"
  "                     [--duration S] [--format mp4|gif] [--fps N] [--audio off|sys|mic|both]\n"
  "                     [--cursor | --no-cursor] [--click-fx] [--out FILE|DIR\\ | --temp] [--json]\n"
  "        CapGo record (--status | --stop) [--json]\n",
  "Aufruf: CapGo record [--full [--monitor N] | --window TARGET | --rect X,Y,W,H]\n"
  "                     --duration S [--format mp4|gif] [--fps N] [--audio off|sys|mic|both]\n"
  "                     [--cursor | --no-cursor] [--click-fx] [--out FILE|DIR\\ | --temp] [--json]\n"
  "        CapGo record --start [--full [--monitor N] | --window TARGET | --rect X,Y,W,H]\n"
  "                     [--duration S] [--format mp4|gif] [--fps N] [--audio off|sys|mic|both]\n"
  "                     [--cursor | --no-cursor] [--click-fx] [--out FILE|DIR\\ | --temp] [--json]\n"
  "        CapGo record (--status | --stop) [--json]\n",
  "Uso: CapGo record [--full [--monitor N] | --window TARGET | --rect X,Y,W,H]\n"
  "                  --duration S [--format mp4|gif] [--fps N] [--audio off|sys|mic|both]\n"
  "                  [--cursor | --no-cursor] [--click-fx] [--out FILE|DIR\\ | --temp] [--json]\n"
  "     CapGo record --start [--full [--monitor N] | --window TARGET | --rect X,Y,W,H]\n"
  "                  [--duration S] [--format mp4|gif] [--fps N] [--audio off|sys|mic|both]\n"
  "                  [--cursor | --no-cursor] [--click-fx] [--out FILE|DIR\\ | --temp] [--json]\n"
  "     CapGo record (--status | --stop) [--json]\n")
X(HELP_ANNOTATE,
  "用法：CapGo annotate --image FILE (--spec FILE | --ops JSON | --stdin) [--out FILE|DIR\\ | --temp] [--json]\n",
  "用法：CapGo annotate --image FILE (--spec FILE | --ops JSON | --stdin) [--out FILE|DIR\\ | --temp] [--json]\n",
  "Usage: CapGo annotate --image FILE (--spec FILE | --ops JSON | --stdin) [--out FILE|DIR\\ | --temp] [--json]\n",
  "使い方：CapGo annotate --image FILE (--spec FILE | --ops JSON | --stdin) [--out FILE|DIR\\ | --temp] [--json]\n",
  "사용법: CapGo annotate --image FILE (--spec FILE | --ops JSON | --stdin) [--out FILE|DIR\\ | --temp] [--json]\n",
  "Usage : CapGo annotate --image FILE (--spec FILE | --ops JSON | --stdin) [--out FILE|DIR\\ | --temp] [--json]\n",
  "Aufruf: CapGo annotate --image FILE (--spec FILE | --ops JSON | --stdin) [--out FILE|DIR\\ | --temp] [--json]\n",
  "Uso: CapGo annotate --image FILE (--spec FILE | --ops JSON | --stdin) [--out FILE|DIR\\ | --temp] [--json]\n")
X(HELP_SCROLL,
  "用法：CapGo scroll (--window TARGET | --rect X,Y,W,H | --full [--monitor N])\n"
  "                   [--steps N] [--wheel N] [--delay MS] [--max-height PX]\n"
  "                   [--max-width PX] [--timeout S] [--scroll-at X,Y]\n"
  "                   [--out FILE|DIR\\ | --temp] [--json]\n",
  "用法：CapGo scroll (--window TARGET | --rect X,Y,W,H | --full [--monitor N])\n"
  "                   [--steps N] [--wheel N] [--delay MS] [--max-height PX]\n"
  "                   [--max-width PX] [--timeout S] [--scroll-at X,Y]\n"
  "                   [--out FILE|DIR\\ | --temp] [--json]\n",
  "Usage: CapGo scroll (--window TARGET | --rect X,Y,W,H | --full [--monitor N])\n"
  "                    [--steps N] [--wheel N] [--delay MS] [--max-height PX]\n"
  "                    [--max-width PX] [--timeout S] [--scroll-at X,Y]\n"
  "                    [--out FILE|DIR\\ | --temp] [--json]\n",
  "使い方：CapGo scroll (--window TARGET | --rect X,Y,W,H | --full [--monitor N])\n"
  "                     [--steps N] [--wheel N] [--delay MS] [--max-height PX]\n"
  "                     [--max-width PX] [--timeout S] [--scroll-at X,Y]\n"
  "                     [--out FILE|DIR\\ | --temp] [--json]\n",
  "사용법: CapGo scroll (--window TARGET | --rect X,Y,W,H | --full [--monitor N])\n"
  "                     [--steps N] [--wheel N] [--delay MS] [--max-height PX]\n"
  "                     [--max-width PX] [--timeout S] [--scroll-at X,Y]\n"
  "                     [--out FILE|DIR\\ | --temp] [--json]\n",
  "Usage : CapGo scroll (--window TARGET | --rect X,Y,W,H | --full [--monitor N])\n"
  "                     [--steps N] [--wheel N] [--delay MS] [--max-height PX]\n"
  "                     [--max-width PX] [--timeout S] [--scroll-at X,Y]\n"
  "                     [--out FILE|DIR\\ | --temp] [--json]\n",
  "Aufruf: CapGo scroll (--window TARGET | --rect X,Y,W,H | --full [--monitor N])\n"
  "                     [--steps N] [--wheel N] [--delay MS] [--max-height PX]\n"
  "                     [--max-width PX] [--timeout S] [--scroll-at X,Y]\n"
  "                     [--out FILE|DIR\\ | --temp] [--json]\n",
  "Uso: CapGo scroll (--window TARGET | --rect X,Y,W,H | --full [--monitor N])\n"
  "                  [--steps N] [--wheel N] [--delay MS] [--max-height PX]\n"
  "                  [--max-width PX] [--timeout S] [--scroll-at X,Y]\n"
  "                  [--out FILE|DIR\\ | --temp] [--json]\n")
X(MONITORS_EMPTY,
  "未检测到显示器\n", "未偵測到顯示器\n", "No monitors detected\n", "モニターが検出されません\n",
  "모니터가 감지되지 않았습니다\n", "Aucun écran détecté\n", "Keine Monitore erkannt\n", "No se detectaron monitores\n")
X(WINDOWS_EMPTY,
  "未找到匹配的可见窗口\n", "找不到符合的可見視窗\n", "No matching visible windows\n",
  "一致する表示中ウィンドウがありません\n", "일치하는 보이는 창이 없습니다\n", "Aucune fenêtre visible correspondante\n",
  "Keine passenden sichtbaren Fenster\n", "No hay ventanas visibles que coincidan\n")
X(ERR_NO_SOURCE,
  "请指定识别来源：--image、--full、--window、--rect 或 --wait\n",
  "請指定辨識來源：--image、--full、--window、--rect 或 --wait\n",
  "Specify a source: --image, --full, --window, --rect, or --wait\n",
  "入力元を指定してください：--image / --full / --window / --rect / --wait\n",
  "대상을 지정하세요: --image, --full, --window, --rect 또는 --wait\n",
  "Précisez une source : --image, --full, --window, --rect ou --wait\n",
  "Quelle angeben: --image, --full, --window, --rect oder --wait\n",
  "Especifica un origen: --image, --full, --window, --rect o --wait\n")

#elif defined(SETUP)

X(FONT, "Microsoft YaHei UI", "Microsoft JhengHei UI", "Segoe UI", "Yu Gothic UI", "Malgun Gothic", "Segoe UI",
  "Segoe UI", "Segoe UI")
X(S_CAPTION,
  "安装 CapGo", "安裝 CapGo", "Install CapGo", "CapGo のインストール", "CapGo 설치",
  "Installer CapGo", "CapGo installieren", "Instalar CapGo")
X(S_SUB,
  "极度轻量的快速截图贴图工具", "極度輕量的快速截圖貼圖工具", "A tiny, fast screenshot and pin tool",
  "超軽量で高速なスクリーンショット＆ピン留めツール", "아주 가볍고 빠른 화면 캡처, 고정 도구",
  "Captures et épingles, ultralégères et rapides", "Winzig und schnell: Screenshots und Pins",
  "Capturar y fijar, rápido y ultraligero")
X(S_PATH,
  "安装到 %s", "安裝到 %s", "Install to %s", "インストール先：%s", "설치 위치: %s", "Installer dans %s",
  "Installieren in %s", "Instalar en %s")
X(S_BROWSE,
  "更改位置…", "變更位置…", "Change folder…", "場所を変更…", "위치 변경…", "Changer le dossier…",
  "Ordner ändern…", "Cambiar carpeta…")
X(S_AUTOSTART,
  "开机启动", "開機啟動", "Start with Windows", "Windows 起動時に実行", "Windows 시작 시 실행",
  "Lancer au démarrage", "Mit Windows starten", "Iniciar con Windows")
X(S_OCR,
  "同时安装文字识别模块（另下载 12 MB）", "同時安裝文字辨識模組（另下載 12 MB）", "Also install text recognition (12 MB download)",
  "文字認識モジュールも導入 (12 MB ダウンロード)", "텍스트 인식 모듈도 설치 (12 MB 다운로드)",
  "Installer aussi la reconnaissance de texte (12 Mo)", "Texterkennung mitinstallieren (12 MB Download)",
  "Instalar también el reconocimiento de texto (12 MB)")
X(S_INSTALL, "安装", "安裝", "Install", "インストール", "설치", "Installer", "Installieren", "Instalar")
X(S_CANCEL, "取消", "取消", "Cancel", "キャンセル", "취소", "Annuler", "Abbrechen", "Cancelar")
X(S_DONE_OWN,
  "装好了，CapGo 已在后台运行。", "裝好了，CapGo 已在背景執行。",
  "Done. CapGo is running in the background.", "完了しました。CapGo はバックグラウンドで実行中です。",
  "설치 완료. CapGo가 백그라운드에서 실행 중입니다.", "C'est prêt. CapGo tourne en arrière-plan.",
  "Fertig. CapGo läuft im Hintergrund.", "Listo. CapGo se ejecuta en segundo plano.")
X(S_DONE,
  "装好了，按 F1 截图，按 F3 贴图。", "裝好了，按 F1 截圖，按 F3 貼圖。",
  "Done. Press F1 to capture, F3 to pin.", "完了しました。F1 でキャプチャ、F3 でピン留めできます。",
  "설치 완료. 캡처는 F1, 고정은 F3입니다.", "C'est prêt. F1 pour capturer, F3 pour épingler.",
  "Fertig. F1 zum Aufnehmen, F3 zum Anheften.", "Listo. F1 para capturar, F3 para fijar.")
X(S_FINISH, "完成", "完成", "Finish", "完了", "완료", "Terminer", "Fertig", "Finalizar")
X(S_FAILED,
  "安装失败：无法写入程序文件。", "安裝失敗：無法寫入程式檔案。",
  "Install failed: cannot write the program files.",
  "インストールに失敗しました。プログラムファイルを書き込めません。",
  "설치 실패: 프로그램 파일을 쓸 수 없습니다.",
  "Échec de l'installation : impossible d'écrire les fichiers du programme.",
  "Installation fehlgeschlagen: Programmdateien lassen sich nicht schreiben.",
  "Error al instalar: no se pueden escribir los archivos del programa.")
/* also the name of the Start menu shortcut (install.h) */
X(UNINST_TITLE,
  "卸载 CapGo", "解除安裝 CapGo", "Uninstall CapGo", "CapGo のアンインストール", "CapGo 제거",
  "Désinstaller CapGo", "CapGo deinstallieren", "Desinstalar CapGo")

#else

/* the font of every window and of the text drawn on screenshots and pins */
X(FONT, "Microsoft YaHei UI", "Microsoft JhengHei UI", "Segoe UI", "Yu Gothic UI", "Malgun Gothic", "Segoe UI",
  "Segoe UI", "Segoe UI")

/* ---- replies to commands (main.c) ---- */
X(ERR_BAD_HOTKEY,
  "无法识别的热键：%s（例：F1、Ctrl+Alt+A、Shift+F3、none）\n",
  "無法辨識的快速鍵：%s（例：F1、Ctrl+Alt+A、Shift+F3、none）\n",
  "Bad hotkey: %s (e.g. F1, Ctrl+Alt+A, Shift+F3, none)\n",
  "無効なホットキー：%s（例：F1、Ctrl+Alt+A、Shift+F3、none）\n",
  "잘못된 단축키: %s (예: F1, Ctrl+Alt+A, Shift+F3, none)\n",
  "Raccourci invalide : %s (ex. F1, Ctrl+Alt+A, Shift+F3, none)\n",
  "Ungültiges Tastenkürzel: %s (z. B. F1, Ctrl+Alt+A, Shift+F3, none)\n",
  "Atajo no válido: %s (p. ej. F1, Ctrl+Alt+A, Shift+F3, none)\n")
X(ERR_GDI_DXGI,
  "--gdi 和 --dxgi 只能选一个\n", "--gdi 和 --dxgi 只能選一個\n", "Use --gdi or --dxgi, not both\n",
  "--gdi と --dxgi は同時に使えません\n", "--gdi와 --dxgi는 함께 쓸 수 없습니다\n",
  "--gdi ou --dxgi, pas les deux\n", "Nur --gdi oder --dxgi, nicht beides\n", "Usa --gdi o --dxgi, no ambos\n")
/* status: the hotkey labels in the order of HK_*, at most 15 columns wide */
X(ST_HK_CAPTURE,
  "截图热键", "截圖快速鍵", "Capture key", "キャプチャキー", "캡처 단축키", "Touche capture", "Aufnahmetaste",
  "Atajo capturar")
X(ST_HK_COPY,
  "截屏复制热键", "截圖複製快速鍵", "Capture & copy", "撮影とコピー", "캡처 및 복사", "Capturer/copier", "Aufn. & kopieren",
  "Capturar/copiar")
X(ST_HK_QUICK,
  "快速截屏热键", "快速截圖快速鍵", "Quick capture", "クイック撮影", "빠른 캡처", "Capture rapide", "Schnellaufnahme",
  "Captura rápida")
X(ST_HK_PIN,
  "贴图热键", "貼圖快速鍵", "Pin key", "ピン留めキー", "고정 단축키", "Touche épingle", "Pin-Taste",
  "Atajo fijar")
X(ST_HK_TOGGLE,
  "显示/隐藏贴图", "隱藏/顯示貼圖", "Show/hide pins", "ピン表示切替", "고정 표시/숨김", "Voir/masquer",
  "Pins ein/aus", "Ver/ocultar")
X(ST_HK_OCR, "识别文字热键", "辨識文字快速鍵", "Read text key", "文字認識キー", "인식 단축키", "Touche texte", "Texttaste", "Atajo texto")
X(ST_HK_OCRCOPY, "复制文字热键", "複製文字快速鍵", "Copy text key", "文字コピーキー", "복사 단축키", "Touche copie", "Kopiertaste",
  "Atajo copiar")
X(ST_HK_PICK,
  "取色器热键", "取色器快速鍵", "Picker key", "カラーピッカーキー", "색상 추출 단축키", "Touche pipette",
  "Farbwähler-Taste", "Atajo cuentagotas")
X(ST_HK_RECORD,
  "录屏热键", "螢幕錄影快速鍵", "Recording key", "録画キー", "녹화 단축키", "Touche enregistrement",
  "Bildschirmaufnahme-Taste", "Atajo grabar")
X(ST_HK_SHELF_TOGGLE,
  "贴图架热键", "貼圖架快速鍵", "Pin shelf key", "シェルフキー", "선반 단축키", "Touche tablette",
  "Ablagetaste", "Atajo estante")
X(ST_HK_SHELF_ADD,
  "收至贴图架", "收至貼圖架", "Send to shelf", "シェルフへ追加", "선반에 넣기", "Vers tablette",
  "In Ablage", "Al estante")
X(ST_RUNNING,
  "CapGo %s 正在后台运行（PID %lu）\n", "CapGo %s 正在背景執行（PID %lu）\n",
  "CapGo %s is running (PID %lu)\n", "CapGo %s 実行中（PID %lu）\n", "CapGo %s 실행 중 (PID %lu)\n",
  "CapGo %s est lancé (PID %lu)\n", "CapGo %s läuft (PID %lu)\n", "CapGo %s en ejecución (PID %lu)\n")
X(UNSET, "未设置", "未設定", "None", "未設定", "없음", "Aucun", "Nicht belegt", "Sin asignar")
X(ST_HK_FAILED,
  "（注册失败：可能已被其他程序占用）", "（註冊失敗：可能已被其他程式佔用）",
  " (failed: another app may be using it)", "（登録失敗：他のアプリが使用中かもしれません）",
  " (등록 실패: 다른 앱이 사용 중일 수 있음)", " (échec : peut-être pris par une autre appli)",
  " (fehlgeschlagen: evtl. von anderer App belegt)", " (falló: puede que lo use otra app)")
X(ST_BACKEND,
  "截屏方式", "截圖方式", "Capture mode", "キャプチャ方式", "캡처 방식", "Mode capture", "Aufnahmemodus",
  "Modo de captura")
X(ST_DXGI,
  "DXGI 显卡直读", "DXGI 顯示卡直讀", "DXGI (GPU)", "DXGI（GPU 直接取得）", "DXGI (GPU)", "DXGI (GPU)",
  "DXGI (GPU)", "DXGI (GPU)")
X(ST_DXGI_STARTING,
  "DXGI 初始化中", "DXGI 初始化中", "DXGI starting", "DXGI 初期化中", "DXGI 초기화 중", "DXGI démarre",
  "DXGI startet", "Iniciando DXGI")
X(ST_PINS, "贴图数量", "貼圖數量", "Pins", "ピンの数", "고정 이미지 수", "Épingles", "Pins", "Fijadas")
X(ST_LAST,
  "上次截图", "上次截圖", "Last capture", "前回", "마지막 캡처", "Dernière fois", "Letzte Aufnahme",
  "Última captura")
/* "<1> 12.3 <2> 4.5 <3> 6.7 <4>" */
X(ST_LAST_1,
  "热键到画面出现 ", "快速鍵到畫面出現 ", "key to screen ", "キーから表示まで ", "키 입력부터 표시까지 ",
  "de la touche à l'écran ", "Taste bis Bild ", "de tecla a pantalla ")
X(ST_LAST_2, " ms（抓屏 ", " ms（擷取 ", " ms (grab ", " ms（取得 ", " ms (캡처 ", " ms (capture ", " ms (Erfassen ",
  " ms (captura ")
X(ST_LAST_3, "，绘制 ", "，繪製 ", ", draw ", "、描画 ", ", 그리기 ", ", dessin ", ", Zeichnen ", ", dibujo ")
X(ST_LAST_4, "）\n", "）\n", ")\n", "）\n", ")\n", ")\n", ")\n", ")\n")
/* tray icon tooltip */
X(TRAY_CAPTURE,
  "\n截屏 %s", "\n截圖 %s", "\nCapture %s", "\nキャプチャ %s", "\n캡처 %s", "\nCapturer %s", "\nAufnehmen %s",
  "\nCapturar %s")
X(TRAY_PIN,
  "\n贴图 %s", "\n貼圖 %s", "\nPin %s", "\nピン留め %s", "\n고정 %s", "\nÉpingler %s", "\nAnheften %s",
  "\nFijar %s")
X(UPD_BALLOON_TITLE,
  "CapGo 有新版本", "CapGo 有新版本", "CapGo update", "CapGo の新バージョン", "CapGo 새 버전",
  "Mise à jour de CapGo", "CapGo-Update", "Actualización de CapGo")
X(UPD_BALLOON_TEXT,
  "%s 已发布，点这里更新。", "%s 已發布，點這裡更新。", "%s is out. Click to update.",
  "%s が公開されました。クリックで更新できます。", "%s 출시. 클릭하여 업데이트하세요.",
  "%s est disponible. Cliquez pour mettre à jour.", "%s ist da. Zum Aktualisieren klicken.",
  "%s disponible. Haz clic para actualizar.")
X(CAP_FAILED,
  "截屏失败\n", "截圖失敗\n", "Capture failed\n", "キャプチャに失敗しました\n", "캡처 실패\n",
  "Échec de la capture\n", "Aufnahme fehlgeschlagen\n", "Error al capturar\n")
X(CAP_OUTSIDE,
  "区域不在屏幕范围内\n", "區域不在螢幕範圍內\n", "The area is off screen\n", "範囲が画面の外です\n",
  "영역이 화면 밖입니다\n", "Zone hors de l'écran\n", "Bereich liegt außerhalb des Bildschirms\n",
  "Zona fuera de la pantalla\n")
X(NO_MEMORY,
  "内存不足\n", "記憶體不足\n", "Out of memory\n", "メモリ不足\n", "메모리 부족\n", "Mémoire insuffisante\n",
  "Zu wenig Speicher\n", "Memoria insuficiente\n")
/* "<1> 4.5 <2>" */
X(CAP_DONE_1,
  "已截取 %d×%d（抓屏 ", "已截圖 %d×%d（擷取 ", "Captured %d×%d (grab ", "%d×%d をキャプチャしました（取得 ",
  "%d×%d 캡처됨 (캡처 ", "Capturé %d×%d (capture ", "%d×%d aufgenommen (Erfassen ", "Capturado %d×%d (captura ")
X(CAP_DONE_2, " ms）\n", " ms）\n", " ms)\n", " ms）\n", " ms)\n", " ms)\n", " ms)\n", " ms)\n")
X(SAVED,
  "已保存：%s\n", "已儲存：%s\n", "Saved: %s\n", "保存しました：%s\n", "저장됨: %s\n", "Enregistré : %s\n",
  "Gespeichert: %s\n", "Guardado: %s\n")
X(SAVE_FAILED,
  "保存失败：%s\n", "儲存失敗：%s\n", "Save failed: %s\n", "保存に失敗しました：%s\n", "저장 실패: %s\n",
  "Échec de l'enregistrement : %s\n", "Speichern fehlgeschlagen: %s\n", "Error al guardar: %s\n")
X(COPIED,
  "已复制到剪贴板\n", "已複製到剪貼簿\n", "Copied to the clipboard\n", "クリップボードにコピーしました\n",
  "클립보드에 복사됨\n", "Copié dans le presse-papiers\n", "In die Zwischenablage kopiert\n",
  "Copiado al portapapeles\n")
X(COPY_FAILED,
  "复制到剪贴板失败\n", "複製到剪貼簿失敗\n", "Copy to the clipboard failed\n",
  "クリップボードへのコピーに失敗しました\n", "클립보드 복사 실패\n", "Échec de la copie\n",
  "Kopieren fehlgeschlagen\n", "Error al copiar\n")
X(PINNED,
  "已贴到屏幕\n", "已貼到螢幕\n", "Pinned to the screen\n", "画面にピン留めしました\n", "화면에 고정됨\n",
  "Épinglé à l'écran\n", "Angeheftet\n", "Fijado en pantalla\n")
X(PIN_FAILED,
  "贴图失败\n", "貼圖失敗\n", "Pin failed\n", "ピン留めに失敗しました\n", "고정 실패\n",
  "Échec de l'épinglage\n", "Anheften fehlgeschlagen\n", "Error al fijar\n")
X(CAPTURING,
  "正在截图中\n", "正在截圖\n", "A capture is in progress\n", "キャプチャ中です\n", "캡처 중입니다\n",
  "Capture en cours\n", "Eine Aufnahme läuft bereits\n", "Captura en curso\n")
/* `capture --wait`: how the capture ended */
X(CAP_SEL,
  "已截取 %d×%d\n", "已截圖 %d×%d\n", "Captured %d×%d\n", "%d×%d をキャプチャしました\n", "%d×%d 캡처됨\n",
  "Capturé %d×%d\n", "%d×%d aufgenommen\n", "Capturado %d×%d\n")
X(CAP_CANNOT,
  "无法开始截图\n", "無法開始截圖\n", "Cannot start a capture\n", "キャプチャを開始できません\n",
  "캡처를 시작할 수 없습니다\n", "Impossible de lancer la capture\n", "Aufnahme lässt sich nicht starten\n",
  "No se puede iniciar la captura\n")
X(ERR_RECT,
  "--rect 的格式是 X,Y,宽,高，例如 --rect 0,0,800,600\n", "--rect 的格式是 X,Y,寬,高，例如 --rect 0,0,800,600\n",
  "--rect takes X,Y,width,height, e.g. --rect 0,0,800,600\n",
  "--rect の形式は X,Y,幅,高さ です（例：--rect 0,0,800,600）\n",
  "--rect 형식은 X,Y,너비,높이입니다 (예: --rect 0,0,800,600)\n",
  "--rect attend X,Y,largeur,hauteur, ex. --rect 0,0,800,600\n",
  "--rect erwartet X,Y,Breite,Höhe, z. B. --rect 0,0,800,600\n",
  "--rect usa X,Y,ancho,alto, p. ej. --rect 0,0,800,600\n")
X(ERR_READ_IMAGE,
  "无法读取图片：%s\n", "無法讀取圖片：%s\n", "Cannot read the image: %s\n", "画像を読み込めません：%s\n",
  "이미지를 읽을 수 없습니다: %s\n", "Image illisible : %s\n", "Bild nicht lesbar: %s\n",
  "No se puede leer la imagen: %s\n")
X(CLIP_EMPTY,
  "剪贴板里没有图片或文字\n", "剪貼簿裡沒有圖片或文字\n", "No image or text in the clipboard\n",
  "クリップボードに画像もテキストもありません\n", "클립보드에 이미지나 텍스트가 없습니다\n",
  "Ni image ni texte dans le presse-papiers\n", "Kein Bild oder Text in der Zwischenablage\n",
  "No hay imagen ni texto en el portapapeles\n")
/* the same while text is not pinned (G_PIN_TEXT off) */
X(CLIP_NO_IMAGE,
  "剪贴板里没有图片\n", "剪貼簿裡沒有圖片\n", "No image in the clipboard\n", "クリップボードに画像がありません\n",
  "클립보드에 이미지가 없습니다\n", "Aucune image dans le presse-papiers\n", "Kein Bild in der Zwischenablage\n",
  "No hay ninguna imagen en el portapapeles\n")
X(CLIP_FAILED,
  "读取剪贴板失败\n", "讀取剪貼簿失敗\n", "Cannot read the clipboard\n", "クリップボードを読み取れません\n",
  "클립보드를 읽을 수 없습니다\n", "Presse-papiers illisible\n", "Zwischenablage nicht lesbar\n",
  "No se puede leer el portapapeles\n")
X(PIN_DONE,
  "已贴图 %d×%d\n", "已貼圖 %d×%d\n", "Pinned %d×%d\n", "%d×%d をピン留めしました\n", "%d×%d 고정됨\n",
  "Épinglé %d×%d\n", "%d×%d angeheftet\n", "Fijado %d×%d\n")
X(QUIT_DONE,
  "CapGo 已退出\n", "CapGo 已結束\n", "CapGo has quit\n", "CapGo を終了しました\n",
  "CapGo 종료됨\n", "CapGo est fermé\n", "CapGo beendet\n", "CapGo se ha cerrado\n")
X(ERR_SETTINGS,
  "无法打开首选项\n", "無法開啟偏好設定\n", "Cannot open Settings\n", "設定を開けません\n",
  "설정을 열 수 없습니다\n", "Impossible d'ouvrir les préférences\n", "Einstellungen lassen sich nicht öffnen\n",
  "No se pueden abrir los ajustes\n")
X(ERR_UNKNOWN_CMD,
  "不认识的命令：%s（用 CapGo help 查看用法）\n", "未知的指令：%s（用 CapGo help 查看用法）\n",
  "Unknown command: %s (see CapGo help)\n", "不明なコマンド：%s（使い方は CapGo help）\n",
  "알 수 없는 명령: %s (CapGo help 참고)\n", "Commande inconnue : %s (voir CapGo help)\n",
  "Unbekannter Befehl: %s (siehe CapGo help)\n", "Comando desconocido: %s (ver CapGo help)\n")

/* ---- tray menu ---- */
X(M_CAPTURE, "截屏", "截圖", "Capture", "キャプチャ", "캡처", "Capturer", "Aufnehmen", "Capturar")
X(M_PIN, "贴图", "貼圖", "Pin", "ピン留め", "고정", "Épingler", "Anheften", "Fijar")
X(M_SHOW_PINS,
  "显示所有贴图", "顯示所有貼圖", "Show all pins", "すべてのピンを表示", "고정 이미지 모두 표시",
  "Afficher les épingles", "Alle Pins einblenden", "Mostrar las fijadas")
X(M_HIDE_PINS,
  "隐藏所有贴图", "隱藏所有貼圖", "Hide all pins", "すべてのピンを隠す", "고정 이미지 모두 숨기기",
  "Masquer les épingles", "Alle Pins ausblenden", "Ocultar las fijadas")
X(M_CLOSE_PINS,
  "关闭所有贴图", "關閉所有貼圖", "Close all pins", "すべてのピンを閉じる", "고정 이미지 모두 닫기",
  "Fermer les épingles", "Alle Pins schließen", "Cerrar las fijadas")
X(M_SHELF_TOGGLE,
  "显隐贴图架", "顯示/隱藏貼圖架", "Toggle pin shelf", "ピンシェルフ切替", "핀 선반 토글",
  "Afficher la tablette", "Pin-Ablage ein/aus", "Mostrar/ocultar estante")
X(M_SHELF_ADD,
  "剪贴板收至贴图架", "剪貼簿收至貼圖架", "Send clipboard to shelf", "クリップボードをシェルフへ", "클립보드를 선반에 넣기",
  "Presse-papiers vers tablette", "Zwischenablage in Ablage", "Portapapeles al estante")
X(M_DISABLE_HK,
  "禁用快捷键", "停用快速鍵", "Disable hotkeys", "ホットキーを無効化", "단축키 비활성화",
  "Désactiver les raccourcis", "Tastenkürzel deaktivieren", "Desactivar atajos")
X(M_SETTINGS, "首选项...", "偏好設定...", "Settings...", "設定...", "설정...", "Préférences...",
  "Einstellungen...", "Ajustes...")
X(M_HELP, "帮助", "說明", "Help", "ヘルプ", "도움말", "Aide", "Hilfe", "Ayuda")
X(M_UPDATE,
  "检查更新", "檢查更新", "Check for updates", "更新を確認", "업데이트 확인", "Rechercher des mises à jour",
  "Nach Updates suchen", "Buscar actualizaciones")
X(M_ABOUT,
  "关于 CapGo", "關於 CapGo", "About CapGo", "CapGo について", "CapGo 정보",
  "À propos de CapGo", "Über CapGo", "Acerca de CapGo")
X(M_EXIT, "退出", "結束", "Quit", "終了", "종료", "Quitter", "Beenden", "Salir")
X(TAGLINE,
  "轻量、快速的截图与贴图工具", "輕量、快速的截圖與貼圖工具", "A light, fast screenshot and pin tool",
  "軽くて速いスクリーンショット＆ピン留めツール", "가볍고 빠른 화면 캡처, 고정 도구",
  "Captures et épingles, légères et rapides", "Schlank und schnell: Screenshots und Pins",
  "Capturar y fijar, rápido y ligero")
X(HK_WARN_1,
  "有热键注册失败，可能已被其他程序（比如 Snipaste）占用：\n\n",
  "有快速鍵註冊失敗，可能已被其他程式（例如 Snipaste）佔用：\n\n",
  "Some hotkeys could not be registered. Another app (Snipaste, say) may be using them:\n\n",
  "登録できないホットキーがあります。他のアプリ（Snipaste など）が使用中かもしれません：\n\n",
  "일부 단축키를 등록하지 못했습니다. 다른 앱(예: Snipaste)이 사용 중일 수 있습니다:\n\n",
  "Raccourcis indisponibles, peut-être pris par une autre appli (Snipaste, par exemple) :\n\n",
  "Einige Tastenkürzel sind schon belegt, evtl. von einer anderen App (etwa Snipaste):\n\n",
  "No se pudieron registrar algunos atajos. Puede que otra app (como Snipaste) los use:\n\n")
X(HK_WARN_2,
  "\n可以在托盘图标的首选项里换一个。", "\n可以在系統匣圖示的偏好設定裡換一個。",
  "\nChange them in Settings, from the tray icon.", "\nトレイアイコンの設定から変更できます。",
  "\n트레이 아이콘의 설정에서 바꿀 수 있습니다.",
  "\nChangez-les dans les préférences, depuis l'icône de la zone de notification.",
  "\nÄndern lassen sie sich in den Einstellungen über das Tray-Symbol.",
  "\nCámbialos en los ajustes, desde el icono de la bandeja.")

/* ---- preferences (settings.c, CapGo.rc) ---- */
X(SETTINGS_TITLE,
  "CapGo", "CapGo", "CapGo", "CapGo", "CapGo",
  "CapGo", "CapGo", "CapGo")
X(SHORTCUTS_TITLE,
  "CapGo 快捷键", "CapGo 快速鍵", "CapGo Shortcuts", "CapGo ショートカット", "CapGo 단축키",
  "Raccourcis de CapGo", "CapGo-Tastenkürzel", "Atajos de CapGo")
/* the tabs, in the order of PG_* */
X(TAB_GENERAL, "常规", "一般", "General", "全般", "일반", "Général", "Allgemein", "General")
X(TAB_CAPTURE, "截屏", "截圖", "Capture", "キャプチャ", "캡처", "Capture", "Aufnahme", "Captura")
X(TAB_TOOLBAR, "工具栏", "工具列", "Toolbar", "ツールバー", "도구 모음", "Barre d’outils", "Werkzeugleiste", "Barra de herramientas")
X(TAB_HOTKEYS, "控制", "快速鍵", "Hotkeys", "ホットキー", "단축키", "Raccourcis", "Tasten", "Atajos")
X(TAB_UPDATE, "更新", "更新", "Update", "更新", "업데이트", "Mise à jour", "Update", "Actualización")
X(TAB_OCR, "文字识别", "文字辨識", "OCR", "OCR", "OCR", "OCR", "OCR", "OCR")
X(TAB_ABOUT, "关于", "關於", "About", "情報", "정보", "À propos", "Info", "Acerca de")
X(G_AUTOSTART,
  "开机启动", "開機啟動", "Start with Windows", "Windows 起動時に実行", "Windows 시작 시 실행",
  "Lancer au démarrage", "Mit Windows starten", "Iniciar con Windows")
X(G_TRAY,
  "显示托盘图标", "顯示系統匣圖示", "Show the tray icon", "トレイアイコンを表示", "트레이 아이콘 표시",
  "Icône dans la zone de notification", "Tray-Symbol anzeigen", "Mostrar el icono de la bandeja")
X(G_TRAY_HIDDEN,
  "托盘图标已隐藏 打开首选项的方法：\n\t1- 再次运行CapGo.exe\n\t2- 贴图时 右键菜单打开首选项",
  "系統匣圖示已隱藏 開啟偏好設定的方法：\n\t1- 再次執行CapGo.exe\n\t2- 貼圖時 右鍵選單開啟偏好設定",
  "The tray icon is hidden. To open Settings:\n\t1- Start CapGo.exe again\n\t2- Right-click a pin and choose Settings",
  "トレイアイコンを非表示にしました。設定を開く方法：\n\t1- CapGo.exe をもう一度起動する\n\t2- ピン留めを右クリックして設定を開く",
  "트레이 아이콘을 숨겼습니다. 설정을 여는 방법:\n\t1- CapGo.exe를 다시 실행\n\t2- 고정 이미지를 마우스 오른쪽 버튼으로 클릭하고 설정 선택",
  "L'icône est masquée. Pour ouvrir les préférences :\n\t1- Relancez CapGo.exe\n\t2- Clic droit sur une épingle, puis Préférences",
  "Das Tray-Symbol ist ausgeblendet. So öffnen Sie die Einstellungen:\n\t1- CapGo.exe erneut starten\n\t2- Rechtsklick auf einen Pin, dann Einstellungen",
  "El icono está oculto. Para abrir los ajustes:\n\t1- Vuelve a iniciar CapGo.exe\n\t2- Clic derecho en una imagen fijada y elige Ajustes")
X(G_PIN_TOP,
  "贴图置顶", "貼圖置頂", "Keep pins on top", "ピンを常に手前に表示", "고정 이미지를 항상 위에",
  "Épingles toujours au premier plan", "Pins immer im Vordergrund", "Imágenes fijadas siempre visibles")
X(G_PIN_FRAME,
  "贴图阴影和边框", "貼圖陰影和邊框", "Pin shadow and border", "ピン留めの影と枠線",
  "고정 이미지 그림자 및 테두리", "Ombre et bordure des épingles", "Schatten und Rahmen für Pins",
  "Sombra y borde de imágenes fijadas")
X(G_PIN_TEXT,
  "剪贴板文字贴图", "剪貼簿文字貼圖", "Pin clipboard text", "クリップボードのテキストをピン留めする",
  "클립보드의 텍스트 고정", "Épingler le texte du presse-papiers", "Text aus der Zwischenablage anheften",
  "Fijar el texto del portapapeles")
X(P_SHELF_HEAD,
  "贴图架", "貼圖架", "Pin shelf", "ピンシェルフ", "핀 선반",
  "Tablette d'épingles", "Pin-Ablage", "Estante de pines")
X(G_SHELF_ENABLED,
  "启用顶部贴图架（悬停顶边展开，支持拖出图片与拖动贴图吸附）",
  "啟用頂部貼圖架（懸停頂邊展開，支援拖出圖片與拖動貼圖吸附）",
  "Enable top-edge pin shelf (hover top edge, drag out, or drop pins)",
  "上端ピンシェルフを有効にする（上端ホバー・ドラッグ出力・吸着）",
  "상단 핀 선반 사용 (상단 마우스 오버, 드래그 내보내기, 끌어다 놓기)",
  "Activer la tablette supérieure (survol en haut, glisser-déposer)",
  "Obere Pin-Ablage aktivieren (oberer Rand, Herausziehen, Andocken)",
  "Activar estante superior (borde superior, arrastrar y acoplar)")
X(G_SHELF_AUTO,
  "每次截图后自动放入贴图架", "每次截圖後自動放入貼圖架", "Automatically add captures to pin shelf",
  "キャプチャ後に自動でシェルフへ追加", "캡처 후 자동으로 핀 선반에 추가",
  "Ajouter automatiquement chaque capture à la tablette", "Aufnahmen automatisch in die Pin-Ablage legen",
  "Añadir capturas automáticamente al estante")
X(G_SHELF_MAX,
  "最多保留图片数量:", "最多保留圖片數量:", "Maximum stored images:", "最大保存枚数:",
  "최대 보관 이미지 수:", "Nombre maximal d'images :", "Maximale Bilderanzahl:", "Máximo de imágenes:")
X(G_LANG, "语言:", "語言:", "Language:", "言語:", "언어:", "Langue :", "Sprache:", "Idioma:")
X(G_LANG_AUTO, "自动（%s）", "自動（%s）", "Auto (%s)", "自動（%s）", "자동 (%s)", "Auto (%s)", "Automatisch (%s)",
  "Automático (%s)")
X(G_THEME, "外观主题", "外觀主題", "Theme", "テーマ", "테마", "Thème", "Design", "Tema")
X(G_THEME_AUTO, "跟随系统", "跟隨系統", "Same as Windows", "Windows に合わせる", "Windows 설정 따름", "Comme Windows",
  "Wie Windows", "Como Windows")
X(G_THEME_LIGHT, "浅色", "淺色", "Light", "ライト", "밝게", "Clair", "Hell", "Claro")
X(G_THEME_DARK, "深色", "深色", "Dark", "ダーク", "어둡게", "Sombre", "Dunkel", "Oscuro")
X(G_INI_GROUP,
  "配置文件存储位置", "設定檔位置", "Settings file", "設定ファイルの場所", "설정 파일 위치",
  "Fichier de réglages", "Einstellungsdatei", "Archivo de ajustes")
X(G_PATH, "路径:", "路徑:", "Path:", "パス:", "경로:", "Chemin :", "Pfad:", "Ruta:")
X(G_OPEN_DIR,
  "打开所在文件夹", "開啟資料夾", "Open folder", "フォルダーを開く", "폴더 열기", "Ouvrir le dossier",
  "Ordner öffnen", "Abrir carpeta")
X(G_OPEN_INI, "打开", "開啟", "Open", "開く", "열기", "Ouvrir", "Öffnen", "Abrir")
X(G_DEBUG_LOG,
  "记录调试日志", "記錄除錯日誌", "Write debug log", "デバッグログを記録", "디버그 로그 기록",
  "Enregistrer le journal de débogage", "Debug-Protokoll schreiben", "Guardar registro de depuración")
X(G_DEBUG_LOG_NOTE,
  "将截屏、长截图、快捷键等关键事件与异常写入配置目录的 CapGo.log，方便排查问题。",
  "將截圖、長截圖、快捷鍵等關鍵事件與異常寫入設定檔目錄的 CapGo.log，方便排查問題。",
  "Writes key capture, scrolling screenshot, hotkey, and error events to CapGo.log next to the settings file.",
  "キャプチャ・スクロール・ショートカット・エラーの記録を設定フォルダーの CapGo.log に保存します。",
  "캡처, 스크롤 캡처, 단축키, 오류 기록을 설정 폴더의 CapGo.log에 저장합니다.",
  "Enregistre les événements de capture, capture défilante, raccourcis et erreurs dans CapGo.log.",
  "Schreibt Aufnahme-, Scroll-, Tastenkürzel- und Fehlerereignisse in CapGo.log im Einstellungsordner.",
  "Guarda eventos de captura, captura larga, atajos y errores en CapGo.log junto al archivo de ajustes.")
X(G_OPEN_LOG,
  "打开日志文件", "開啟日誌檔", "Open log file", "ログファイルを開く", "로그 파일 열기",
  "Ouvrir le fichier journal", "Protokolldatei öffnen", "Abrir archivo de registro")
X(DEFAULTS, "恢复默认", "還原預設值", "Reset", "既定に戻す", "기본값 복원", "Réinitialiser", "Zurücksetzen",
  "Restablecer")
X(C_MODE, "截屏方式:", "截圖方式:", "Mode:", "方式:", "방식:", "Mode :", "Modus:", "Modo:")
X(C_DXGI, "极速（DXGI）", "極速（DXGI）", "Fast (DXGI)", "高速（DXGI）", "고속 (DXGI)", "Rapide (DXGI)",
  "Schnell (DXGI)", "Rápido (DXGI)")
X(C_GDI, "省内存（GDI）", "省記憶體（GDI）", "Low memory (GDI)", "省メモリ（GDI）", "메모리 절약 (GDI)",
  "Économe (GDI)", "Sparsam (GDI)", "Ligero (GDI)")
/* the tooltips of the two ways to capture */
X(C_DXGI_TIP,
  "直接读取显卡画面，常驻约 50 MB 驱动内存。", "直接讀取顯示卡畫面，驅動程式約佔 50 MB 記憶體。",
  "Reads the screen from the GPU and keeps about 50 MB of driver memory.",
  "GPU から画面を直接取得します。ドライバーが常時約 50 MB を使います。",
  "GPU에서 화면을 직접 읽으며 드라이버가 약 50MB를 계속 씁니다.",
  "Lit l'écran depuis le GPU, le pilote occupe environ 50 Mo.",
  "Liest das Bild von der GPU und belegt dauerhaft etwa 50 MB Treiberspeicher.",
  "Lee la pantalla desde la GPU y ocupa unos 50 MB de memoria del controlador.")
X(C_GDI_TIP,
  "不占额外内存，多屏高分辨率时会慢一些。", "不佔額外記憶體，多螢幕高解析度時會慢一些。",
  "Keeps no extra memory, but is a little slower on big screens.",
  "追加メモリは使いませんが、高解像度のマルチモニターでは少し遅くなります。",
  "추가 메모리는 없지만 고해상도 다중 모니터에서는 조금 느립니다.",
  "Aucune mémoire en plus, mais un peu plus lent sur de grands écrans.",
  "Kein zusätzlicher Speicher, aber auf großen Bildschirmen etwas langsamer.",
  "Sin memoria extra, pero algo más lento en pantallas grandes.")
/* what a capture offers under the mouse, in the order of DETECT_* */
X(C_DETECT, "自动识别:", "自動辨識:", "Detect:", "自動検出:", "자동 감지:", "Détection :", "Erkennung:", "Detección:")
X(C_DETECT_CONTROLS,
  "窗口和控件", "視窗和控制項", "Windows and controls", "ウィンドウとコントロール", "창과 컨트롤",
  "Fenêtres et contrôles", "Fenster und Steuerelemente", "Ventanas y controles")
X(C_DETECT_WINDOWS, "仅窗口", "僅視窗", "Windows only", "ウィンドウのみ", "창만", "Fenêtres seulement", "Nur Fenster",
  "Solo ventanas")
X(C_DETECT_ELEMENTS,
  "窗口和界面元素", "視窗和介面元素", "Windows and UI elements", "ウィンドウと UI 要素", "창과 UI 요소",
  "Fenêtres et éléments d'interface", "Fenster und Oberflächenelemente", "Ventanas y elementos de interfaz")
X(C_EXIT_ASK,
  "退出截屏时提示", "結束截圖時提示", "Ask before leaving a capture", "キャプチャ終了時に確認する", "캡처를 종료할 때 확인",
  "Demander avant de quitter une capture", "Vor dem Verlassen einer Aufnahme fragen",
  "Preguntar antes de salir de una captura")
X(C_SAVE_DIR,
  "默认保存位置", "預設儲存位置", "Default save location", "既定の保存先", "기본 저장 위치",
  "Dossier d'enregistrement par défaut", "Standardspeicherort", "Carpeta de guardado predeterminada")
X(C_REC_DIR,
  "录屏保存位置", "錄影儲存位置", "Recording save location", "録画の保存先", "녹화 저장 위치",
  "Dossier des enregistrements", "Speicherort für Aufnahmen", "Carpeta de grabaciones")
X(C_REC_SAME,
  "（同默认保存位置）", "（同預設儲存位置）", "(same as the default)", "（既定の保存先と同じ）",
  "(기본 저장 위치와 같음)", "(comme le dossier par défaut)", "(wie der Standardspeicherort)",
  "(igual que la carpeta predeterminada)")
X(C_CHANGE, "更改…", "變更…", "Change…", "変更…", "변경…", "Changer…", "Ändern…", "Cambiar…")
X(C_NAME, "文件名格式:", "檔案名稱格式:", "File name format:", "ファイル名の形式:", "파일 이름 형식:", "Format du nom :",
  "Dateinamenformat:", "Formato del nombre:")
X(C_APP_NAME, "文件名前加上:", "檔案名稱前加上:", "Start the file name with:", "ファイル名の先頭に付ける:",
  "파일 이름 앞에 붙이기:", "Commencer le nom du fichier par :", "Dateinamen beginnen mit:",
  "Empezar el nombre del archivo con:")
/* what goes there, in the order of Config.app_title */
X(C_APP_PROGRAM, "程序名", "程式名稱", "the program's name", "プログラム名", "프로그램 이름", "le nom du programme",
  "dem Programmnamen", "el nombre del programa")
X(C_APP_TITLE, "窗口标题", "視窗標題", "the window's title", "ウィンドウのタイトル", "창 제목", "le titre de la fenêtre",
  "dem Fenstertitel", "el título de la ventana")
X(C_ALSO_SAVE,
  "截图时同时保存文件", "截圖時同時儲存檔案", "Also save each capture as a file", "キャプチャ時にファイルにも保存する",
  "캡처할 때 파일로도 저장", "Enregistrer aussi chaque capture dans un fichier",
  "Aufnahmen zusätzlich als Datei speichern", "Guardar también cada captura en un archivo")
/* the question itself (main.c): its text, its box, its button */
X(LEAVE_ASK,
  "确认退出本次截屏？", "確定要結束這次截圖嗎？", "Leave this capture?", "このキャプチャを終了しますか？", "이 캡처를 종료할까요?",
  "Quitter cette capture ?", "Diese Aufnahme verlassen?", "¿Salir de esta captura?")
X(LEAVE_KEEP, "退出时提示", "結束時提示", "Ask when leaving", "終了時に確認する", "종료할 때 확인", "Demander en quittant",
  "Beim Verlassen fragen", "Preguntar al salir")
X(LEAVE_YES, "退出", "結束", "Leave", "終了", "종료", "Quitter", "Verlassen", "Salir")
X(H_CAPTURE, "截屏:", "截圖:", "Capture:", "キャプチャ:", "캡처:", "Capturer :", "Aufnehmen:", "Capturar:")
X(H_COPY,
  "截屏并自动复制:", "截圖並自動複製:", "Capture and copy:", "キャプチャしてコピー:", "캡처 후 자동 복사:",
  "Capturer et copier :", "Aufnahme kopieren:", "Capturar y copiar:")
X(H_QUICK, "快速截屏:", "快速截圖:", "Quick capture:", "クイック撮影:", "빠른 캡처:", "Capture rapide :", "Schnellaufnahme:",
  "Captura rápida:")
X(H_PIN, "贴图:", "貼圖:", "Pin:", "ピン留め:", "고정:", "Épingler :", "Anheften:", "Fijar:")
X(H_TOGGLE,
  "隐藏/显示所有贴图:", "隱藏/顯示所有貼圖:", "Hide/show pins:", "ピン表示切替:", "고정 표시/숨김:",
  "Masquer/afficher :", "Pins ein/aus:", "Ocultar/mostrar:")
X(H_OCR, "识别文字:", "辨識文字:", "Read text:", "文字認識:", "텍스트 인식:", "Lire le texte :", "Text erkennen:", "Leer texto:")
X(H_OCRCOPY, "复制文字:", "複製文字:", "Copy text:", "文字コピー:", "텍스트 복사:", "Copier le texte :", "Text kopieren:",
  "Copiar texto:")
X(H_PICK, "取色器:", "取色器:", "Color picker:", "カラーピッカー:", "색상 추출:", "Pipette :", "Farbwähler:",
  "Cuentagotas:")
X(H_RECORD, "录屏:", "螢幕錄影:", "Screen recording:", "画面録画:", "화면 녹화:", "Filmer l'écran :",
  "Bildschirmaufnahme:", "Grabar pantalla:")
X(H_SHELF_TOGGLE,
  "显隐贴图架:", "顯示/隱藏貼圖架:", "Pin shelf:", "ピンシェルフ:", "핀 선반:", "Tablette :",
  "Pin-Ablage:", "Estante:")
X(H_SHELF_ADD,
  "收至贴图架:", "收至貼圖架:", "Send to shelf:", "シェルフへ追加:", "선반에 넣기:", "Vers la tablette :",
  "In Pin-Ablage:", "Al estante:")
X(H_HINT,
  "单击输入框后按下新的快捷键，Backspace 清除。", "點一下輸入框後按下新的快速鍵，Backspace 清除。",
  "Click a field, then press the new keys. Backspace clears it.",
  "入力欄をクリックして新しいキーを押します。Backspace で解除。",
  "입력란을 클릭하고 새 단축키를 누르세요. Backspace로 지웁니다.",
  "Cliquez sur un champ, puis tapez le raccourci. Retour arrière l'efface.",
  "Feld anklicken, dann die neuen Tasten drücken. Die Rücktaste löscht.",
  "Haz clic en un campo y pulsa las teclas. Retroceso lo borra.")
X(H_FULLSCREEN,
  "全屏程序（如游戏）在前台时让出快捷键", "全螢幕程式（如遊戲）在前景時讓出快速鍵", "Leave the hotkeys to full-screen apps (like games)",
  "全画面のアプリ（ゲームなど）にホットキーを譲る", "전체 화면 앱(게임 등)에 단축키 양보",
  "Laisser les raccourcis aux applis plein écran (jeux…)", "Vollbild-Apps (z. B. Spielen) die Tastenkürzel überlassen",
  "Ceder los atajos en pantalla completa (juegos, etc.)")
X(H_APPS,
  "让出快捷键的程序:", "讓出快速鍵的程式:", "Leave the hotkeys to:", "ホットキーを譲るアプリ:", "단축키를 양보할 앱:",
  "Laisser les raccourcis à :", "Tastenkürzel überlassen:", "Ceder los atajos a:")
X(H_APPS_BTN, "管理", "管理", "Manage", "管理", "관리", "Gérer", "Verwalten", "Gestionar")
/* the window that lists them, and the one that takes them as text */
X(APPS_TITLE,
  "让出快捷键的程序", "讓出快速鍵的程式", "Apps the hotkeys are left to", "ホットキーを譲るアプリ",
  "단축키를 양보할 앱", "Applis auxquelles laisser les raccourcis", "Apps, denen die Tastenkürzel überlassen werden",
  "Apps a las que ceder los atajos")
X(APPS_NEW, "新建(&N)", "新增(&N)", "&New", "新規(&N)", "새로 만들기(&N)", "&Nouveau", "&Neu", "&Nuevo")
X(APPS_EDIT, "编辑(&E)", "編輯(&E)", "&Edit", "編集(&E)", "편집(&E)", "&Modifier", "&Bearbeiten", "&Editar")
X(APPS_BROWSE, "浏览(&B)…", "瀏覽(&B)…", "&Browse…", "参照(&B)…", "찾아보기(&B)…", "Pa&rcourir…", "Durc&hsuchen…",
  "E&xaminar…")
X(APPS_DELETE, "删除(&D)", "刪除(&D)", "&Delete", "削除(&D)", "삭제(&D)", "&Supprimer", "&Löschen", "E&liminar")
X(APPS_TEXT, "编辑文本(&T)…", "編輯文字(&T)…", "Edit &text…", "テキストを編集(&T)…", "텍스트 편집(&T)…",
  "Modifier le &texte…", "&Text bearbeiten…", "Editar &texto…")
X(APPS_TEXT_LABEL,
  "程序的文件名，用 | 隔开:", "程式的檔案名稱，以 | 隔開:", "File names of the apps, with | between them:",
  "アプリのファイル名（| で区切る）:", "앱 파일 이름 (|로 구분):", "Noms de fichier des applis, séparés par | :",
  "Dateinamen der Apps, getrennt durch |:", "Nombres de archivo de las apps, separados por |:")
X(APPS_FILTER, "程序 (*.exe)", "程式 (*.exe)", "Programs (*.exe)", "プログラム (*.exe)", "프로그램 (*.exe)",
  "Programmes (*.exe)", "Programme (*.exe)", "Programas (*.exe)")
X(H_BUILTIN, "内置快捷键", "內建快速鍵", "Shortcuts", "ショートカット", "단축키 목록", "Aide-mémoire",
  "Tastenkürzel", "Ver atajos")
X(OK_BTN, "确定", "確定", "OK", "OK", "확인", "OK", "OK", "Aceptar")
X(U_VERSION,
  "当前版本：%s", "目前版本：%s", "Version %s", "現在のバージョン：%s", "현재 버전: %s", "Version %s",
  "Version %s", "Versión %s")
X(U_CHECK_BTN, "检查更新", "檢查更新", "Check now", "更新を確認", "지금 확인", "Rechercher", "Jetzt suchen",
  "Buscar")
X(U_INSTALL_BTN, "立即更新", "立即更新", "Update now", "今すぐ更新", "지금 업데이트", "Mettre à jour",
  "Aktualisieren", "Actualizar")
X(U_AUTO,
  "自动检查更新", "自動檢查更新", "Check for updates automatically", "自動で更新を確認", "업데이트 자동 확인",
  "Recherche automatique", "Automatisch nach Updates suchen", "Buscar automáticamente")
X(U_HINT,
  "只向 GitHub 查询最新版本号，不上传任何数据。", "只向 GitHub 查詢最新版本號，不上傳任何資料。",
  "Only asks GitHub for the latest version. Nothing is uploaded.",
  "GitHub に最新バージョンを問い合わせるだけで、データは送信しません。",
  "GitHub에서 최신 버전만 확인하며 데이터는 보내지 않습니다.",
  "Demande seulement la dernière version à GitHub. Rien n'est envoyé.",
  "Fragt bei GitHub nur die neueste Version ab. Es wird nichts hochgeladen.",
  "Solo consulta en GitHub la última versión. No se envía nada.")
X(A_LICENSE,
  "开源许可：MIT License", "開源授權：MIT License", "License: MIT", "ライセンス：MIT License",
  "라이선스: MIT", "Licence : MIT", "Lizenz: MIT", "Licencia: MIT")
X(HKF_PRESS, "按下快捷键", "按下快速鍵", "Press the keys", "キーを押してください", "단축키를 누르세요",
  "Tapez le raccourci", "Tasten drücken", "Pulsa las teclas")
/* the shortcut list: three groups, then what each row does and its keys */
X(SC_G_CAPTURE, "截图", "截圖", "Capture", "キャプチャ", "캡처", "Capture", "Aufnahme", "Captura")
X(SC_G_PIN, "贴图", "貼圖", "Pins", "ピン留め", "고정", "Épingles", "Pins", "Fijadas")
X(SC_G_TIPS, "小技巧", "小技巧", "Tips", "ヒント", "팁", "Astuces", "Tipps", "Trucos")
X(SC_START, "开始截图", "開始截圖", "Start a capture", "キャプチャ開始", "캡처 시작", "Lancer une capture",
  "Aufnahme starten", "Capturar")
X(SC_COPY_HK,
  "截屏并自动复制", "截圖並自動複製", "Capture and copy", "キャプチャしてコピー", "캡처 후 자동 복사",
  "Capturer et copier", "Aufnehmen & kopieren", "Capturar y copiar")
X(SC_QUICK,
  "全屏截图并保存", "全螢幕截圖並儲存", "Save the whole screen", "全画面を保存", "전체 화면 저장",
  "Enregistrer tout l'écran", "Ganzen Bildschirm speichern", "Guardar toda la pantalla")
X(SC_WINDOW,
  "选中整个窗口", "選取整個視窗", "Select a whole window", "ウィンドウ全体を選択", "창 전체 선택",
  "Sélectionner une fenêtre", "Ganzes Fenster wählen", "Seleccionar una ventana")
X(SC_COPY, "复制", "複製", "Copy", "コピー", "복사", "Copier", "Kopieren", "Copiar")
X(SC_SAVE, "保存", "儲存", "Save", "保存", "저장", "Enregistrer", "Speichern", "Guardar")
X(SC_PIN, "贴到屏幕", "貼到螢幕", "Pin to the screen", "画面にピン留め", "화면에 고정", "Épingler à l'écran",
  "Anheften", "Fijar en pantalla")
X(SC_OCR, "识别文字", "辨識文字", "Recognize text", "文字を読み取る", "텍스트 인식", "Reconnaître le texte", "Text erkennen",
  "Reconocer texto")
X(SC_LONG, "长截图", "長截圖", "Scrolling capture", "スクロールキャプチャ", "스크롤 캡처", "Capture défilante", "Scrollaufnahme",
  "Captura con desplazamiento")
X(SC_GIF, "录制 GIF", "錄製 GIF", "Record GIF", "GIF 録画", "GIF 녹화", "Enregistrer en GIF",
  "GIF aufnehmen", "Grabar GIF")
X(SC_REC, "录屏", "螢幕錄影", "Screen recording", "画面録画", "화면 녹화", "Enregistrement d'écran",
  "Bildschirmaufnahme", "Grabar pantalla")
X(SC_CANCEL, "退出", "取消", "Cancel", "キャンセル", "취소", "Quitter", "Abbrechen", "Cancelar")
X(SC_UNDO, "撤销", "復原", "Undo", "元に戻す", "실행 취소", "Annuler", "Rückgängig", "Deshacer")
X(SC_PIN_CLIP,
  "把剪贴板贴出来", "把剪貼簿貼出來", "Pin the clipboard", "クリップボードをピン留め", "클립보드 내용 고정",
  "Épingler le presse-papiers", "Zwischenablage anheften", "Fijar el portapapeles")
X(SC_ZOOM, "放大缩小", "縮放", "Zoom", "拡大縮小", "확대/축소", "Zoom", "Zoomen", "Zoom")
X(SC_OPACITY, "调透明度", "調整透明度", "Opacity", "不透明度", "불투명도", "Opacité", "Deckkraft", "Opacidad")
X(SC_CLOSE, "关掉", "關閉", "Close", "閉じる", "닫기", "Fermer", "Schließen", "Cerrar")
X(SC_GROW,
  "选大一点 / 小一点", "選大一點 / 小一點", "Bigger / smaller area", "範囲を広く / 狭く", "영역 넓게 / 좁게",
  "Zone plus grande / petite", "Bereich größer / kleiner", "Zona mayor / menor")
X(SC_NUDGE, "挪一个像素", "移動一個像素", "Move by one pixel", "1 ピクセル移動", "1픽셀 이동",
  "Déplacer d'un pixel", "Um 1 Pixel verschieben", "Mover un píxel")
X(SC_NUDGE10, "挪十个像素", "移動十個像素", "Move by ten pixels", "10 ピクセル移動", "10픽셀 이동",
  "Déplacer de dix pixels", "Um 10 Pixel verschieben", "Mover diez píxeles")
X(SC_COLOR, "取颜色", "取色", "Pick a color", "色を取得", "색상 추출", "Prélever une couleur", "Farbe kopieren",
  "Copiar el color")
X(SC_SIZE, "选区位置和大小", "選取範圍位置和大小", "Selection position and size", "選択範囲の位置とサイズ",
  "선택 영역 위치와 크기", "Position et taille de la sélection", "Position und Größe der Auswahl",
  "Posición y tamaño de la selección")
X(SZ_POS, "位置", "位置", "Position", "位置", "위치", "Position", "Position", "Posición")
X(SZ_SIZE, "大小", "大小", "Size", "サイズ", "크기", "Taille", "Größe", "Tamaño")
X(SZ_PRESET, "预设", "預設", "Preset", "プリセット", "프리셋", "Préréglage", "Vorgabe", "Predefinido")
X(SC_PICKER, "打开取色器", "開啟取色器", "Open the color picker", "カラーピッカーを開く", "색상 추출 열기",
  "Ouvrir la pipette", "Farbwähler öffnen", "Abrir el cuentagotas")
X(SC_RULER, "屏幕标尺", "螢幕標尺", "Screen ruler", "画面定規", "화면 자", "Règle d'écran",
  "Bildschirmlinieal", "Regla de pantalla")
X(SC_EDGE_RULER, "边缘刻度尺", "邊緣刻度尺", "Edge ruler", "画面端の定規", "가장자리 자",
  "Règle de bord", "Randlineal", "Regla de borde")
X(SC_EDGE_RULER_HIDE, "隐藏边缘刻度尺", "隱藏邊緣刻度尺", "Hide the edge ruler", "画面端の定規を隠す",
  "가장자리 자 숨기기", "Masquer la règle de bord", "Randlineal ausblenden", "Ocultar la regla de borde")
X(SC_EDGE_CROSS, "十字线", "十字線", "Crosshair", "十字線", "십자선", "Réticule", "Fadenkreuz", "Retícula")
X(K_CLICK, "单击", "點一下", "Click", "クリック", "클릭", "Clic", "Klick", "Clic")
X(K_ENTER_DBL,
  "Enter 或 双击", "Enter 或 點兩下", "Enter or double-click", "Enter またはダブルクリック", "Enter 또는 더블클릭",
  "Enter ou double-clic", "Enter oder Doppelklick", "Enter o doble clic")
X(K_WHEEL, "滚轮", "滾輪", "Wheel", "ホイール", "휠", "Molette", "Mausrad", "Rueda")
X(K_CTRL_WHEEL, "Ctrl+滚轮", "Ctrl+滾輪", "Ctrl+Wheel", "Ctrl+ホイール", "Ctrl+휠", "Ctrl+Molette", "Ctrl+Mausrad",
  "Ctrl+Rueda")
X(K_DBL_ESC,
  "双击 或 Esc", "點兩下 或 Esc", "Double-click or Esc", "ダブルクリックまたは Esc", "더블클릭 또는 Esc",
  "Double-clic ou Esc", "Doppelklick oder Esc", "Doble clic o Esc")
X(K_WHEEL_CAP,
  "截图时滚轮", "截圖時滾輪", "Wheel while capturing", "キャプチャ中にホイール", "캡처 중 휠",
  "Molette pendant la capture", "Mausrad bei der Aufnahme", "Rueda al capturar")
X(K_ARROWS, "方向键、W A S D", "方向鍵、W A S D", "Arrow keys, W A S D", "矢印キー、W A S D", "방향키, W A S D",
  "Flèches, W A S D", "Pfeiltasten, W A S D", "Flechas, W A S D")
X(K_SHIFT_SAME, "同时按住 Shift", "同時按住 Shift", "The same with Shift", "Shift を押しながら", "Shift를 누른 채",
  "Les mêmes avec Shift", "Dieselben mit Shift", "Las mismas con Shift")
X(K_C_CAP,
  "截图时按 C", "截圖時按 C", "C while capturing", "キャプチャ中に C", "캡처 중 C", "C pendant la capture",
  "C bei der Aufnahme", "C al capturar")
X(SC_UNSET, "（未设置）", "（未設定）", "(none)", "（未設定）", "(없음)", "(aucun)", "(nicht belegt)",
  "(sin asignar)")
/* the update page's status line */
X(U_CHECKING, "正在检查...", "正在檢查...", "Checking...", "確認中...", "확인 중...", "Recherche...",
  "Suche läuft...", "Buscando...")
X(U_CHECK_FAILED, "检查失败。", "檢查失敗。", "Check failed.", "確認に失敗しました。", "확인 실패.",
  "Échec de la recherche.", "Suche fehlgeschlagen.", "Error al buscar.")
X(U_NEWER,
  "有新版本：%s", "有新版本：%s", "New version: %s", "新バージョン：%s", "새 버전: %s",
  "Nouvelle version : %s", "Neue Version: %s", "Nueva versión: %s")
X(U_LATEST,
  "已是最新版本。", "已是最新版本。", "You're up to date.", "最新バージョンです。", "최신 버전입니다.",
  "Vous êtes à jour.", "Alles aktuell.", "Estás al día.")
X(U_NONE,
  "还没有发布的版本。", "還沒有發布的版本。", "No release yet.", "まだリリースがありません。",
  "아직 공개된 버전이 없습니다.", "Aucune version publiée.", "Noch keine Version veröffentlicht.",
  "Aún no hay versiones.")
X(U_NET_FAILED,
  "检查失败，请检查网络。", "檢查失敗，請確認網路。", "Check failed. Is the network up?",
  "確認に失敗。接続を確認してください。", "확인 실패. 네트워크를 확인하세요.", "Échec. Vérifiez le réseau.",
  "Fehlgeschlagen. Netzwerk prüfen.", "Error. Revisa la conexión.")
X(U_CONFIRM,
  "更新时 CapGo 会重新启动，屏幕上的贴图会关掉。\n要继续吗？",
  "更新時 CapGo 會重新啟動，螢幕上的貼圖會關掉。\n要繼續嗎？",
  "Updating restarts CapGo and closes the pins on screen.\nContinue?",
  "更新すると CapGo が再起動し、画面上のピンは閉じられます。\n続けますか？",
  "업데이트하면 CapGo가 다시 시작되고 화면의 고정 이미지가 닫힙니다.\n계속할까요?",
  "La mise à jour relance CapGo et ferme les épingles à l'écran.\nContinuer ?",
  "Das Update startet CapGo neu und schließt die Pins auf dem Bildschirm.\nFortfahren?",
  "Al actualizar, CapGo se reinicia y se cierran las imágenes fijadas.\n¿Continuar?")
X(U_DOWNLOADING, "正在下载...", "正在下載...", "Downloading...", "ダウンロード中...", "다운로드 중...",
  "Téléchargement...", "Download läuft...", "Descargando...")
X(U_DOWNLOAD_PCT,
  "正在下载... %d%%", "正在下載... %d%%", "Downloading... %d%%", "ダウンロード中... %d%%", "다운로드 중... %d%%",
  "Téléchargement... %d%%", "Download läuft... %d%%", "Descargando... %d%%")
X(U_DOWNLOAD_FAILED,
  "下载失败，请稍后再试。", "下載失敗，請稍後再試。", "Download failed. Try again later.",
  "ダウンロード失敗。後でお試しください。", "다운로드 실패. 나중에 다시 시도하세요.",
  "Échec. Réessayez plus tard.", "Fehlgeschlagen. Später erneut versuchen.", "Error. Inténtalo más tarde.")
X(U_INSTALLING, "正在安装...", "正在安裝...", "Installing...", "インストール中...", "설치 중...",
  "Installation...", "Installation läuft...", "Instalando...")
X(U_INSTALL_FAILED,
  "安装失败。", "安裝失敗。", "Install failed.", "インストールに失敗しました。", "설치 실패.",
  "Échec de l'installation.", "Installation fehlgeschlagen.", "Error al instalar.")
X(AUTOSTART_ADD_FAILED,
  "无法创建开机启动快捷方式。", "無法建立開機啟動捷徑。", "Cannot create the startup shortcut.",
  "スタートアップのショートカットを作成できません。", "시작 프로그램 바로 가기를 만들 수 없습니다.",
  "Impossible de créer le raccourci de démarrage.", "Die Autostart-Verknüpfung lässt sich nicht anlegen.",
  "No se puede crear el acceso directo de inicio.")
X(AUTOSTART_DEL_FAILED,
  "无法删除开机启动快捷方式。", "無法刪除開機啟動捷徑。", "Cannot remove the startup shortcut.",
  "スタートアップのショートカットを削除できません。", "시작 프로그램 바로 가기를 삭제할 수 없습니다.",
  "Impossible de supprimer le raccourci de démarrage.", "Die Autostart-Verknüpfung lässt sich nicht löschen.",
  "No se puede quitar el acceso directo de inicio.")

/* ---- uninstall (uninstall.c); the title is also the Start menu shortcut's name ---- */
X(UNINST_TITLE,
  "卸载 CapGo", "解除安裝 CapGo", "Uninstall CapGo", "CapGo のアンインストール", "CapGo 제거",
  "Désinstaller CapGo", "CapGo deinstallieren", "Desinstalar CapGo")
X(UNINST_CONFIRM,
  "要卸载 CapGo 吗？\n程序、设置和快捷方式都会删除。", "要解除安裝 CapGo 嗎？\n程式、設定和捷徑都會刪除。",
  "Uninstall CapGo?\nThe program, its settings and shortcuts will be removed.",
  "CapGo をアンインストールしますか？\nプログラム、設定、ショートカットが削除されます。",
  "CapGo를 제거할까요?\n프로그램, 설정, 바로 가기가 모두 삭제됩니다.",
  "Désinstaller CapGo ?\nLe programme, ses réglages et ses raccourcis seront supprimés.",
  "CapGo deinstallieren?\nProgramm, Einstellungen und Verknüpfungen werden entfernt.",
  "¿Desinstalar CapGo?\nSe eliminarán el programa, sus ajustes y sus accesos directos.")
X(UNINST_DONE,
  "CapGo 已卸载。", "CapGo 已解除安裝。", "CapGo was uninstalled.",
  "CapGo をアンインストールしました。", "CapGo가 제거되었습니다.", "CapGo a été désinstallé.",
  "CapGo wurde deinstalliert.", "CapGo se ha desinstalado.")

/* ---- the comments at the top of CapGo.ini (config.c) ---- */
X(INI_1,
  "; CapGo 设置（删除本文件即恢复默认）\r\n", "; CapGo 設定（刪除本檔案即還原預設值）\r\n",
  "; CapGo settings (delete this file to reset them)\r\n",
  "; CapGo の設定（このファイルを削除すると既定に戻ります）\r\n",
  "; CapGo 설정 (이 파일을 지우면 기본값으로 돌아갑니다)\r\n",
  "; Réglages de CapGo (supprimez ce fichier pour les réinitialiser)\r\n",
  "; CapGo-Einstellungen (Datei löschen setzt sie zurück)\r\n",
  "; Ajustes de CapGo (borra este archivo para restablecerlos)\r\n")
X(INI_2,
  "; 热键写法：F1、Ctrl+Alt+A、Shift+PrtSc，none 表示不用\r\n",
  "; 快速鍵寫法：F1、Ctrl+Alt+A、Shift+PrtSc，none 表示不用\r\n",
  "; hotkeys: F1, Ctrl+Alt+A, Shift+PrtSc, or none\r\n",
  "; ホットキーの書き方：F1、Ctrl+Alt+A、Shift+PrtSc、使わないときは none\r\n",
  "; 단축키 형식: F1, Ctrl+Alt+A, Shift+PrtSc, 사용하지 않으면 none\r\n",
  "; raccourcis : F1, Ctrl+Alt+A, Shift+PrtSc, ou none\r\n",
  "; Tastenkürzel: F1, Ctrl+Alt+A, Shift+PrtSc oder none\r\n",
  "; atajos: F1, Ctrl+Alt+A, Shift+PrtSc, o none\r\n")
X(INI_3,
  "; capture：dxgi 最快，gdi 最省内存\r\n", "; capture：dxgi 最快，gdi 最省記憶體\r\n",
  "; capture: dxgi is the fastest, gdi uses the least memory\r\n", "; capture：dxgi は最速、gdi は省メモリ\r\n",
  "; capture: dxgi가 가장 빠르고 gdi가 메모리를 가장 적게 씁니다\r\n",
  "; capture : dxgi est le plus rapide, gdi le plus économe en mémoire\r\n",
  "; capture: dxgi ist am schnellsten, gdi braucht am wenigsten Speicher\r\n",
  "; capture: dxgi es el más rápido, gdi el que menos memoria usa\r\n")

/* ---- the capture overlay (ov_*.S) ---- */
/* tool bar tooltips: the tools in the order of the buttons */
X(TIP_TOOL1, "矩形  Ctrl+1", "矩形  Ctrl+1", "Rectangle  Ctrl+1", "四角形  Ctrl+1", "사각형  Ctrl+1",
  "Rectangle  Ctrl+1", "Rechteck  Ctrl+1", "Rectángulo  Ctrl+1")
X(TIP_TOOL2, "椭圆  Ctrl+2", "橢圓  Ctrl+2", "Ellipse  Ctrl+2", "楕円  Ctrl+2", "타원  Ctrl+2", "Ellipse  Ctrl+2",
  "Ellipse  Ctrl+2", "Elipse  Ctrl+2")
X(TIP_TOOL3, "直线  Ctrl+3", "直線  Ctrl+3", "Line  Ctrl+3", "直線  Ctrl+3", "직선  Ctrl+3", "Ligne  Ctrl+3",
  "Linie  Ctrl+3", "Línea  Ctrl+3")
X(TIP_TOOL4, "箭头  Ctrl+4", "箭頭  Ctrl+4", "Arrow  Ctrl+4", "矢印  Ctrl+4", "화살표  Ctrl+4", "Flèche  Ctrl+4",
  "Pfeil  Ctrl+4", "Flecha  Ctrl+4")
X(TIP_TOOL5, "画笔  Ctrl+5", "畫筆  Ctrl+5", "Pen  Ctrl+5", "ペン  Ctrl+5", "펜  Ctrl+5", "Crayon  Ctrl+5",
  "Stift  Ctrl+5", "Lápiz  Ctrl+5")
X(TIP_TOOL6, "记号笔  Ctrl+6", "螢光筆  Ctrl+6", "Marker  Ctrl+6", "マーカー  Ctrl+6", "형광펜  Ctrl+6",
  "Surligneur  Ctrl+6", "Textmarker  Ctrl+6", "Resaltador  Ctrl+6")
X(TIP_TOOL7, "马赛克  Ctrl+7", "馬賽克  Ctrl+7", "Mosaic  Ctrl+7", "モザイク  Ctrl+7", "모자이크  Ctrl+7",
  "Mosaïque  Ctrl+7", "Verpixeln  Ctrl+7", "Mosaico  Ctrl+7")
X(TIP_TOOL8, "文字  Ctrl+8", "文字  Ctrl+8", "Text  Ctrl+8", "テキスト  Ctrl+8", "텍스트  Ctrl+8", "Texte  Ctrl+8",
  "Text  Ctrl+8", "Texto  Ctrl+8")
X(TIP_TOOL9, "序号  Ctrl+9", "序號  Ctrl+9", "Number  Ctrl+9", "番号  Ctrl+9", "번호  Ctrl+9", "Numéro  Ctrl+9",
  "Nummer  Ctrl+9", "Número  Ctrl+9")
X(TIP_TOOL10, "聚光灯", "聚光燈", "Spotlight", "スポットライト", "스포트라이트", "Projecteur", "Spotlight", "Foco")
X(TIP_TOOL11, "放大镜", "放大鏡", "Magnifier", "拡大鏡", "돋보기", "Loupe", "Lupe", "Lupa")
X(TIP_UNDO, "撤销  Ctrl+Z", "復原  Ctrl+Z", "Undo  Ctrl+Z", "元に戻す  Ctrl+Z", "실행 취소  Ctrl+Z",
  "Annuler  Ctrl+Z", "Rückgängig  Ctrl+Z", "Deshacer  Ctrl+Z")
X(TIP_REDO, "重做  Ctrl+Y", "重做  Ctrl+Y", "Redo  Ctrl+Y", "やり直し  Ctrl+Y", "다시 실행  Ctrl+Y",
  "Rétablir  Ctrl+Y", "Wiederholen  Ctrl+Y", "Rehacer  Ctrl+Y")
X(TIP_PIN,
  "贴到屏幕  Ctrl+T / F3", "貼到螢幕  Ctrl+T / F3", "Pin to the screen  Ctrl+T / F3", "画面にピン留め  Ctrl+T / F3",
  "화면에 고정  Ctrl+T / F3", "Épingler à l'écran  Ctrl+T / F3", "Anheften  Ctrl+T / F3",
  "Fijar en pantalla  Ctrl+T / F3")
X(TIP_SAVE, "保存  Ctrl+S", "儲存  Ctrl+S", "Save  Ctrl+S", "保存  Ctrl+S", "저장  Ctrl+S", "Enregistrer  Ctrl+S",
  "Speichern  Ctrl+S", "Guardar  Ctrl+S")
X(TIP_QUIT, "退出  Esc", "取消  Esc", "Cancel  Esc", "キャンセル  Esc", "취소  Esc", "Quitter  Esc", "Abbrechen  Esc",
  "Cancelar  Esc")
X(TIP_COPY,
  "复制  Enter / Ctrl+C", "複製  Enter / Ctrl+C", "Copy  Enter / Ctrl+C", "コピー  Enter / Ctrl+C",
  "복사  Enter / Ctrl+C", "Copier  Enter / Ctrl+C", "Kopieren  Enter / Ctrl+C", "Copiar  Enter / Ctrl+C")
X(TIP_OCR,
  "识别文字  Ctrl+O", "辨識文字  Ctrl+O", "Recognize text  Ctrl+O", "文字を読み取る  Ctrl+O", "텍스트 인식  Ctrl+O",
  "Reconnaître le texte  Ctrl+O", "Text erkennen  Ctrl+O", "Reconocer texto  Ctrl+O")
X(TIP_OCRCOPY, "复制文字  Ctrl+Shift+C", "複製文字  Ctrl+Shift+C", "Copy text  Ctrl+Shift+C", "テキストをコピー  Ctrl+Shift+C",
  "텍스트 복사  Ctrl+Shift+C", "Copier le texte  Ctrl+Shift+C", "Text kopieren  Ctrl+Shift+C",
  "Copiar texto  Ctrl+Shift+C")
X(TIP_LONG, "长截图  Ctrl+L", "長截圖  Ctrl+L", "Scrolling capture  Ctrl+L", "スクロールキャプチャ  Ctrl+L", "스크롤 캡처  Ctrl+L",
  "Capture défilante  Ctrl+L", "Scrollaufnahme  Ctrl+L", "Captura con desplazamiento  Ctrl+L")
/* in the property bar, but two of the commands (B_FRONT and B_BACK follow B_LONG) */
X(TIP_FRONT, "置于顶层", "移到最上層", "Bring to front", "最前面へ移動", "맨 앞으로 가져오기", "Mettre au premier plan",
  "In den Vordergrund", "Traer al frente")
X(TIP_BACK, "置于底层", "移到最下層", "Send to back", "最背面へ移動", "맨 뒤로 보내기", "Mettre à l'arrière-plan",
  "In den Hintergrund", "Enviar al fondo")
X(TIP_REC, "录屏  Ctrl+Shift+R", "螢幕錄影  Ctrl+Shift+R", "Record  Ctrl+Shift+R", "画面録画  Ctrl+Shift+R", "화면 녹화  Ctrl+Shift+R",
  "Enregistrer l'écran  Ctrl+Shift+R", "Bildschirm aufnehmen  Ctrl+Shift+R", "Grabar pantalla  Ctrl+Shift+R")
X(TIP_GIF, "录 GIF  Ctrl+Shift+G", "錄製 GIF  Ctrl+Shift+G", "Record GIF  Ctrl+Shift+G", "GIF 録画  Ctrl+Shift+G", "GIF 녹화  Ctrl+Shift+G",
  "Enregistrer en GIF  Ctrl+Shift+G", "GIF aufnehmen  Ctrl+Shift+G", "Grabar GIF  Ctrl+Shift+G")
X(TIP_TRANSLATE, "翻译当前选区", "翻譯目前選取範圍", "Translate selection", "選択範囲を翻訳", "선택 영역 번역",
  "Traduire la sélection", "Auswahl übersetzen", "Traducir selección")
X(TIP_PRIVACY, "隐私截图  Ctrl+Shift+O", "隱私截圖  Ctrl+Shift+O", "Privacy screenshot  Ctrl+Shift+O",
  "プライバシー保護  Ctrl+Shift+O", "개인정보 가림  Ctrl+Shift+O", "Capture privée  Ctrl+Shift+O",
  "Datenschutzaufnahme  Ctrl+Shift+O", "Captura privada  Ctrl+Shift+O")
X(TIP_MORE, "更多", "更多", "More", "その他", "더보기", "Plus", "Mehr", "Más")
/* size controls: -, indicator, + */
X(TIP_SIZE0, "减小粗细  (滚轮)", "減小粗細  (滾輪)", "Decrease size  (wheel)", "細くする  (ホイール)",
  "굵기 줄이기  (휠)", "Réduire la taille  (molette)", "Dünner  (Mausrad)", "Reducir grosor  (rueda)")
X(TIP_SIZE1, "粗细  (滚轮调节)", "粗細  (滾輪調整)", "Size  (wheel to change)", "太さ  (ホイールで調整)",
  "굵기  (휠로 조절)", "Taille  (molette pour changer)", "Stärke  (Mausrad zum Ändern)",
  "Grosor  (rueda para cambiar)")
X(TIP_SIZE2, "增大粗细  (滚轮)", "增大粗細  (滾輪)", "Increase size  (wheel)", "太くする  (ホイール)",
  "굵기 키우기  (휠)", "Agrandir la taille  (molette)", "Dicker  (Mausrad)", "Aumentar grosor  (rueda)")
/* the magnifier's zoom controls: -, indicator, + */
X(TIP_ZOOM2, "缩小倍率  (滚轮)", "縮小倍率  (滾輪)", "Decrease zoom  (wheel)", "倍率を下げる  (ホイール)",
  "배율 줄이기  (휠)", "Réduire le zoom  (molette)", "Zoom verringern  (Mausrad)", "Reducir zoom  (rueda)")
X(TIP_ZOOM3, "放大倍率  (滚轮调节)", "放大倍率  (滾輪調整)", "Zoom  (wheel to change)", "倍率  (ホイールで調整)",
  "배율  (휠로 조절)", "Zoom  (molette pour changer)", "Zoom  (Mausrad zum Ändern)",
  "Zoom  (rueda para cambiar)")
X(TIP_ZOOM4, "增大倍率  (滚轮)", "增大倍率  (滾輪)", "Increase zoom  (wheel)", "倍率を上げる  (ホイール)",
  "배율 키우기  (휠)", "Augmenter le zoom  (molette)", "Zoom erhöhen  (Mausrad)", "Aumentar zoom  (rueda)")
/* the eight colors in the order of the swatches */
X(COLOR_RED, "红色", "紅色", "Red", "赤", "빨강", "Rouge", "Rot", "Rojo")
X(COLOR_ORANGE, "橙色", "橙色", "Orange", "オレンジ", "주황", "Orange", "Orange", "Naranja")
X(COLOR_YELLOW, "黄色", "黃色", "Yellow", "黄", "노랑", "Jaune", "Gelb", "Amarillo")
X(COLOR_GREEN, "绿色", "綠色", "Green", "緑", "초록", "Vert", "Grün", "Verde")
X(COLOR_BLUE, "蓝色", "藍色", "Blue", "青", "파랑", "Bleu", "Blau", "Azul")
X(COLOR_PURPLE, "紫色", "紫色", "Purple", "紫", "보라", "Violet", "Violett", "Morado")
X(COLOR_BLACK, "黑色", "黑色", "Black", "黒", "검정", "Noir", "Schwarz", "Negro")
X(COLOR_WHITE, "白色", "白色", "White", "白", "흰색", "Blanc", "Weiß", "Blanco")
X(COLOR_CUSTOM, "自定义颜色…", "自訂顏色…", "Custom color…", "色を選択…", "사용자 지정 색…", "Couleur personnalisée…", "Eigene Farbe…", "Color personalizado…")
X(COLOR_SAMPLE, "屏幕取色（Esc 或右键取消）", "螢幕取色（Esc 或右鍵取消）", "Pick screen color (Esc or right click to cancel)", "画面から色を取得（Esc または右クリックで取消）", "화면 색 선택 (Esc 또는 오른쪽 클릭으로 취소)", "Prélever une couleur (Échap ou clic droit pour annuler)", "Bildschirmfarbe wählen (Esc oder Rechtsklick: abbrechen)", "Elegir color de pantalla (Esc o clic derecho para cancelar)")
X(MOSAIC_PIXELATE, "方块马赛克", "方塊馬賽克", "Pixelate", "モザイク", "픽셀화", "Pixellisation", "Verpixeln", "Pixelar")
X(MOSAIC_BRUSH_LABEL, "马赛克画笔", "馬賽克畫筆", "Mosaic brush", "モザイクブラシ", "모자이크 브러시", "Pinceau mosaïque", "Mosaikpinsel", "Pincel de mosaico")
X(MOSAIC_GAUSSIAN, "高斯模糊（在区域内滚轮调节强度）", "高斯模糊（在區域內滾動滾輪調整強度）", "Gaussian blur (scroll over the area to adjust)", "ガウスぼかし（領域内でホイールを回して調整）", "가우시안 흐림 (영역 위에서 휠로 강도 조절)", "Flou gaussien (régler avec la molette sur la zone)", "Gaußscher Weichzeichner (Stärke im Bereich mit dem Mausrad ändern)", "Desenfoque gaussiano (ajusta con la rueda sobre el área)")
X(ARROW_SOLID, "实线箭头", "實線箭頭", "Solid arrow", "実線矢印", "실선 화살표", "Flèche en trait plein", "Durchgezogener Pfeil", "Flecha continua")
X(GRADIENT_STROKE, "渐变线条", "漸層線條", "Gradient stroke", "グラデーション線", "그라데이션 선", "Trait dégradé", "Linie mit Farbverlauf", "Trazo degradado")
X(ARROW_DASHED, "虚线箭头", "虛線箭頭", "Dashed arrow", "破線矢印", "파선 화살표", "Flèche en tirets", "Gestrichelter Pfeil", "Flecha discontinua")
X(SHAPE_OUTLINE, "空心", "空心", "Outline", "枠線", "윤곽선", "Contour", "Umriss", "Contorno")
X(AREA_HIGHLIGHTER, "区域荧光笔", "區域螢光筆", "Area highlighter", "範囲マーカー", "영역 형광펜", "Surligneur de zone", "Flächenmarker", "Resaltador de área")
X(SHAPE_GRADIENT_OUTLINE, "渐变描边", "漸層外框", "Gradient outline", "グラデーション枠線", "그라데이션 윤곽선", "Contour dégradé", "Farbverlaufskontur", "Contorno degradado")
X(SHAPE_FILL, "实心填充", "實心填滿", "Solid fill", "塗りつぶし", "단색 채우기", "Remplissage uni", "Vollfüllung", "Relleno sólido")
X(OV_SAVE_FAILED,
  "保存失败，请检查路径和权限。", "儲存失敗，請檢查路徑和權限。", "Save failed. Check the path and permissions.",
  "保存に失敗しました。パスと権限を確認してください。", "저장 실패. 경로와 권한을 확인하세요.",
  "Échec de l'enregistrement. Vérifiez le chemin et les droits.",
  "Speichern fehlgeschlagen. Pfad und Rechte prüfen.", "Error al guardar. Revisa la ruta y los permisos.")
X(REC_SAVED, "录屏已保存", "螢幕錄影已儲存", "Recording saved", "録画を保存しました", "녹화 저장됨",
  "Enregistrement sauvegardé", "Aufnahme gespeichert", "Grabación guardada")
X(REC_FAILED, "录屏失败", "螢幕錄影失敗", "Recording failed", "録画に失敗しました", "녹화 실패",
  "Échec de l'enregistrement", "Aufnahme fehlgeschlagen", "Error al grabar")
X(REC_BUSY, "正在录屏，请先停止", "正在錄影，請先停止", "Recording is already in progress",
  "録画中です。先に停止してください", "녹화 중입니다. 먼저 중지하세요", "Un enregistrement est déjà en cours",
  "Eine Aufnahme läuft bereits", "Ya se está grabando")
X(REC_SAVING, "正在保存…", "正在儲存…", "Saving…", "保存中…", "저장 중…", "Enregistrement…",
  "Wird gespeichert…", "Guardando…")
X(REC_PAUSED, "已暂停", "已暫停", "Paused", "一時停止", "일시 정지", "En pause", "Pausiert", "En pausa")
X(REC_START, "开始录制  Enter", "開始錄影  Enter", "Start  Enter", "録画開始  Enter", "녹화 시작  Enter",
  "Démarrer  Entrée", "Starten  Eingabe", "Iniciar  Intro")
X(REC_CANCEL, "取消  Esc", "取消  Esc", "Cancel  Esc", "キャンセル  Esc", "취소  Esc", "Annuler  Échap",
  "Abbrechen  Esc", "Cancelar  Esc")
X(REC_STOP, "停止录制", "停止錄影", "Stop recording", "録画を停止", "녹화 중지", "Arrêter l'enregistrement",
  "Aufnahme stoppen", "Detener grabación")
X(REC_PAUSE, "暂停  Ctrl+Shift+P", "暫停  Ctrl+Shift+P", "Pause  Ctrl+Shift+P", "一時停止  Ctrl+Shift+P",
  "일시 정지  Ctrl+Shift+P", "Pause  Ctrl+Shift+P", "Pause  Ctrl+Shift+P", "Pausar  Ctrl+Shift+P")
X(REC_RESUME, "继续  Ctrl+Shift+P", "繼續  Ctrl+Shift+P", "Resume  Ctrl+Shift+P", "再開  Ctrl+Shift+P",
  "재개  Ctrl+Shift+P", "Reprendre  Ctrl+Shift+P", "Fortsetzen  Ctrl+Shift+P", "Reanudar  Ctrl+Shift+P")
X(REC_DISCARD, "放弃录制", "放棄錄影", "Discard recording", "録画を破棄", "녹화 버리기",
  "Supprimer l'enregistrement", "Aufnahme verwerfen", "Descartar grabación")
X(REC_CURSOR, "录制鼠标", "錄製游標", "Record cursor", "カーソルを録画", "커서 녹화", "Capturer le curseur",
  "Cursor aufnehmen", "Grabar cursor")
X(REC_CLICK_FX, "点击高亮", "點擊高亮", "Click highlight", "クリック強調", "클릭 강조", "Surligner les clics",
  "Klick hervorheben", "Resaltar clics")
X(REC_COUNTDOWN, "倒计时", "倒數計時", "Countdown", "カウントダウン", "카운트다운", "Compte à rebours",
  "Countdown", "Cuenta atrás")
X(REC_AUD_OFF, "无声", "無聲", "Off", "無音", "끔", "Muet", "Aus", "Sin audio")
X(REC_AUD_SYS, "系统音", "系統音", "System", "システム", "시스템", "Système", "System", "Sistema")
X(REC_AUD_MIC, "麦克风", "麥克風", "Mic", "マイク", "마이크", "Micro", "Mikro", "Micro")
X(REC_AUD_BOTH, "全部", "全部", "Both", "両方", "모두", "Les deux", "Beide", "Ambos")
X(REC_MUTE, "静音", "靜音", "Mute", "ミュート", "음소거", "Couper le son", "Stummschalten", "Silenciar")
X(REC_UNMUTE, "取消静音", "取消靜音", "Unmute", "ミュート解除", "음소거 해제", "Réactiver le son",
  "Ton einschalten", "Activar audio")
X(REC_COPY_FILE, "复制文件", "複製檔案", "Copy file", "ファイルをコピー", "파일 복사", "Copier le fichier",
  "Datei kopieren", "Copiar archivo")
X(REC_OPEN_DIR, "打开位置", "開啟位置", "Open folder", "フォルダを開く", "폴더 열기", "Ouvrir le dossier",
  "Ordner öffnen", "Abrir carpeta")
X(REC_PLAY, "播放", "播放", "Play", "再生", "재생", "Lire", "Abspielen", "Reproducir")
X(REC_COPY_PATH, "复制路径", "複製路徑", "Copy path", "パスをコピー", "경로 복사", "Copier le chemin",
  "Pfad kopieren", "Copiar ruta")

/* ---- pins (pin.c) ---- */
X(PIN_OPACITY, "不透明度 %d%%", "不透明度 %d%%", "Opacity %d%%", "不透明度 %d%%", "불투명도 %d%%", "Opacité %d%%",
  "Deckkraft %d%%", "Opacidad %d%%")
X(PIN_COPIED, "已复制", "已複製", "Copied", "コピーしました", "복사됨", "Copié", "Kopiert", "Copiado")
X(PIN_SAVED, "已保存", "已儲存", "Saved", "保存しました", "저장됨", "Enregistré", "Gespeichert", "Guardado")
X(PIN_SAVE_FAILED, "保存失败", "儲存失敗", "Save failed", "保存できません", "저장 실패", "Échec", "Fehlgeschlagen",
  "Error al guardar")
X(PM_COPY, "复制\tCtrl+C", "複製\tCtrl+C", "Copy\tCtrl+C", "コピー\tCtrl+C", "복사\tCtrl+C", "Copier\tCtrl+C",
  "Kopieren\tCtrl+C", "Copiar\tCtrl+C")
X(PM_SAVE,
  "另存为...\tCtrl+S", "另存新檔...\tCtrl+S", "Save as...\tCtrl+S", "名前を付けて保存...\tCtrl+S",
  "다른 이름으로 저장...\tCtrl+S", "Enregistrer sous...\tCtrl+S", "Speichern unter...\tCtrl+S",
  "Guardar como...\tCtrl+S")
X(PM_RESET, "恢复原始大小", "原始大小", "Original size", "元のサイズに戻す", "원래 크기로", "Taille d'origine",
  "Originalgröße", "Tamaño original")
X(PM_CLOSE, "关闭\tEsc", "關閉\tEsc", "Close\tEsc", "閉じる\tEsc", "닫기\tEsc", "Fermer\tEsc", "Schließen\tEsc",
  "Cerrar\tEsc")
X(PM_OCR, "复制文字", "複製文字", "Copy text", "テキストをコピー", "텍스트 복사", "Copier le texte", "Text kopieren",
  "Copiar texto")
X(PM_TOP_ALL, "置顶所有贴图", "置頂所有貼圖", "All pins on top", "すべてのピンを手前に表示", "모든 고정 이미지를 위에",
  "Toutes les épingles au premier plan", "Alle Pins im Vordergrund", "Todas las imágenes siempre visibles")
X(PM_TOP, "置顶这个贴图", "置頂這張貼圖", "This pin on top", "このピンを手前に表示", "이 고정 이미지를 위에",
  "Cette épingle au premier plan", "Diesen Pin im Vordergrund", "Esta imagen siempre visible")
X(PM_TO_SHELF,
  "收到贴图架", "收到貼圖架", "Send to pin shelf", "シェルフへしまう", "선반에 보관",
  "Envoyer vers la tablette", "In Pin-Ablage legen", "Enviar al estante")

/* ---- pin shelf (shelf/) ---- */
X(SH_EMPTY,
  "暂无暂存图片 · 拖动贴图到顶部或按快捷键入架",
  "尚無暫存圖片 · 拖動貼圖到頂部或按快速鍵入架",
  "Shelf is empty · Drag a pin to top or press hotkey",
  "画像がありません · ピンを上端へドラッグまたはキーで追加",
  "보관된 이미지 없음 · 고정 이미지를 위로 끌거나 단축키를 누르세요",
  "Tablette vide · Glissez une épingle en haut ou utilisez le raccourci",
  "Ablage leer · Pin nach oben ziehen oder Tastenkürzel drücken",
  "Estante vacío · Arrastra arriba o usa el atajo")
X(SH_DROP_HINT,
  "松手收到贴图架", "放開收到貼圖架", "Drop to store in pin shelf", "離してシェルフに収納",
  "놓아서 선반에 보관", "Relâcher pour ranger", "Loslassen zum Ablegen", "Suelta para guardar")
X(SH_COPIED, "已复制到剪贴板", "已複製到剪貼簿", "Copied", "コピーしました", "복사됨", "Copié", "Kopiert", "Copiado")
X(SH_SAVED, "已保存", "已儲存", "Saved", "保存しました", "저장됨", "Enregistré", "Gespeichert", "Guardado")
X(SH_SAVE_FAILED, "保存失败", "儲存失敗", "Save failed", "保存できません", "저장 실패", "Échec", "Fehlgeschlagen",
  "Error al guardar")
X(SH_UNPIN,
  "取下贴到桌面", "取下貼到桌面", "Pin to screen", "デスクトップへピン留め", "바탕화면에 고정",
  "Épingler à l'écran", "Anheften", "Fijar en pantalla")
X(SH_COPY,
  "复制图片", "複製圖片", "Copy image", "画像をコピー", "이미지 복사",
  "Copier l'image", "Bild kopieren", "Copiar imagen")
X(SH_SAVE,
  "另存为...", "另存新檔...", "Save as...", "名前を付けて保存...", "다른 이름으로 저장...",
  "Enregistrer sous...", "Speichern unter...", "Guardar como...")
X(SH_OCR,
  "识别文字", "辨識文字", "Read text", "文字認識", "텍스트 인식",
  "Lire le texte", "Text erkennen", "Leer texto")
X(SH_OPEN_DIR,
  "打开缓存位置", "開啟快取位置", "Open cache folder", "キャッシュを開く", "캐시 폴더 열기",
  "Ouvrir le cache", "Cache-Ordner öffnen", "Abrir caché")
X(SH_REMOVE,
  "移出贴图架", "移出貼圖架", "Remove", "削除", "제거", "Retirer", "Entfernen", "Quitar")
X(SH_CLEAR_ALL,
  "清空贴图架", "清空貼圖架", "Clear all", "すべて削除", "모두 비우기",
  "Tout vider", "Alle leeren", "Vaciar todo")

/* ---- text recognition (ocr.c) ---- */
X(PRIVACY_CAPTURE, "隐私截图", "隱私截圖", "Privacy screenshot", "プライバシー保護スクリーンショット", "개인정보 가림 캡처",
  "Capture anonymisée", "Anonymisierter Screenshot", "Captura anonimizada")
X(PRIVACY_BODY, "敏感正文遮挡范围", "敏感內文遮蔽範圍", "Sensitive message text", "本文のマスク範囲", "민감한 본문 가림 범위",
  "Texte sensible à masquer", "Sensible Textstellen", "Texto sensible que se oculta")
X(PRIVACY_KEYWORDS, "仅关键字", "僅關鍵字", "Keywords only", "キーワードのみ", "키워드만",
  "Mots-clés seuls", "Nur Schlüsselwörter", "Solo palabras clave")
X(PRIVACY_LINE, "整行", "整行", "Whole line", "行全体", "줄 전체", "Ligne entière", "Ganze Zeile", "Línea completa")
X(PRIVACY_REVIEW, "已添加马赛克，请检查后导出", "已加上馬賽克，請檢查後匯出", "Masks added. Review before sharing.",
  "モザイクを追加しました。共有前にご確認ください", "가림 처리했습니다. 공유 전에 확인하세요.",
  "Masques ajoutés. Vérifiez avant de partager.", "Verpixelung vor dem Teilen prüfen.", "Revise las zonas pixeladas antes de compartir.")
X(PRIVACY_NONE, "未找到可自动遮挡的区域，请检查选区", "未找到可自動遮蔽的區域，請檢查選取範圍", "No masks found. Check the selection.",
  "マスク対象が見つかりません。選択範囲をご確認ください", "가릴 영역을 찾지 못했습니다. 선택 영역을 확인하세요.",
  "Aucune zone détectée. Vérifiez la sélection.", "Keine Bereiche erkannt. Auswahl prüfen.", "No se detectaron zonas. Revise la selección.")
X(OCR_WORKING, "正在识别...", "正在辨識...", "Reading the text...", "読み取り中...", "인식 중...",
  "Lecture du texte...", "Text wird erkannt...", "Leyendo el texto...")
X(OCR_COPIED, "文字已复制", "文字已複製", "Text copied", "テキストをコピーしました", "텍스트 복사됨", "Texte copié",
  "Text kopiert", "Texto copiado")
X(QUICK_SAVED, "截图已保存", "截圖已儲存", "Screenshot saved", "スクリーンショットを保存しました", "스크린샷 저장됨",
  "Capture enregistrée", "Screenshot gespeichert", "Captura guardada")
X(OCR_NONE, "没有识别到文字", "沒有辨識到文字", "No text found", "文字が見つかりません", "텍스트를 찾지 못했습니다",
  "Aucun texte trouvé", "Kein Text gefunden", "No se encontró texto")
X(OCR_MISSING,
  "还没有安装文字识别模块", "尚未安裝文字辨識模組", "The text recognition module is not installed",
  "文字認識モジュールがインストールされていません", "텍스트 인식 모듈이 설치되지 않았습니다",
  "Le module de reconnaissance de texte n'est pas installé", "Das Texterkennungsmodul ist nicht installiert",
  "El módulo de reconocimiento de texto no está instalado")
X(O_SMALL_INSTALL, "下载 Small 模型", "下載 Small 模型", "Download Small", "Small をダウンロード", "Small 다운로드", "Télécharger Small", "Small herunterladen", "Descargar Small")
X(O_SMALL_USE, "使用 Small", "使用 Small", "Use Small", "Small を使用", "Small 사용", "Utiliser Small", "Small verwenden", "Usar Small")
X(O_TINY_USE, "切换到 Tiny", "切換到 Tiny", "Switch to Tiny", "Tiny に切り替え", "Tiny로 전환", "Passer à Tiny", "Zu Tiny wechseln", "Cambiar a Tiny")
X(O_SMALL_REMOVE, "移除 Small", "移除 Small", "Remove Small", "Small を削除", "Small 제거", "Supprimer Small", "Small entfernen", "Eliminar Small")
X(O_SYSTEM_ERROR, "Windows OCR 不可用，请安装系统 OCR 语言包或 CapGo OCR 模块。", "Windows OCR 無法使用，請安裝系統 OCR 語言套件或 CapGo OCR 模組。", "Install a Windows OCR language or the CapGo OCR module.", "Windows OCR 言語または CapGo OCR モジュールをインストールしてください。", "Windows OCR 언어 또는 CapGo OCR 모듈을 설치하세요.", "Installez une langue OCR Windows ou le module OCR CapGo.", "Windows-OCR-Sprache oder CapGo-OCR-Modul installieren.", "Instala un idioma OCR de Windows o el módulo OCR de CapGo.")
X(OCR_FAILED, "识别失败", "辨識失敗", "Text recognition failed", "文字認識に失敗しました", "텍스트 인식 실패",
  "Échec de la reconnaissance", "Texterkennung fehlgeschlagen", "Error al reconocer el texto")
X(OCR_COPY, "复制", "複製", "Copy", "コピー", "복사", "Copier", "Kopieren", "Copiar")
X(OCR_TABLE, "表格", "表格", "Table", "表", "표", "Tableau", "Tabelle", "Tabla")

/* ---- the long screenshot (scroll.c) ---- */
X(LONG_HINT, "请手动滚动页面，自动拼接", "請手動捲動頁面，自動拼接", "Scroll the page manually: it stitches as you go", "ページを手動でスクロールすると自動でつなぎます",
  "페이지를 직접 스크롤하면 자동으로 이어 붙입니다", "Faites défiler la page : elle est assemblée au fur et à mesure",
  "Seite manuell scrollen: wird laufend zusammengesetzt", "Desplaza la página manualmente: se une sobre la marcha")
X(LONG_LOST, "滚得太快了，往回滚一点", "捲得太快了，往回捲一點", "Too fast: scroll back a little", "速すぎます。少し戻してください", "너무 빠릅니다. 조금 되돌려 주세요",
  "Trop vite : revenez un peu en arrière", "Zu schnell: ein Stück zurückscrollen",
  "Demasiado rápido: vuelve un poco atrás")
X(LONG_FULL, "已经到最大长度", "已達最大長度", "As long as it can get", "これ以上は長くできません", "최대 길이에 도달했습니다",
  "Longueur maximale atteinte", "Maximale Länge erreicht", "Longitud máxima alcanzada")
X(LONG_EDIT_TITLE,
  "长图标注", "長圖標註", "Annotate long screenshot", "長いスクショを編集", "긴 스크린샷 편집",
  "Annoter la capture longue", "Scroll-Screenshot bearbeiten", "Anotar captura larga")
X(LONG_EDIT_HINT,
  "滚轮滚动 · Ctrl+滚轮缩放 · Ctrl+Z 撤销 · Enter 复制",
  "滾輪捲動 · Ctrl+滾輪縮放 · Ctrl+Z 復原 · Enter 複製",
  "Wheel scroll · Ctrl+Wheel zoom · Ctrl+Z undo · Enter copy",
  "ホイールでスクロール · Ctrl+ホイールで拡大縮小 · Ctrl+Z 元に戻す · Enter コピー",
  "휠 스크롤 · Ctrl+휠 확대/축소 · Ctrl+Z 실행 취소 · Enter 복사",
  "Molette défiler · Ctrl+Molette zoomer · Ctrl+Z annuler · Entrée copier",
  "Mausrad scrollen · Strg+Rad zoomen · Strg+Z rückgängig · Enter kopieren",
  "Rueda desplazar · Ctrl+Rueda zoom · Ctrl+Z deshacer · Enter copiar")

/* ---- preferences: the text recognition page (settings.c, ocr_get.c) ---- */
X(O_STATE_NONE, "文字识别模块：未安装", "文字辨識模組：未安裝", "Text recognition module: not installed", "文字認識モジュール: 未インストール",
  "텍스트 인식 모듈: 설치되지 않음", "Module de reconnaissance de texte : non installé", "Texterkennungsmodul: nicht installiert",
  "Módulo de reconocimiento de texto: no instalado")
X(O_STATE_OK, "文字识别模块：已安装（%d MB）", "文字辨識模組：已安裝（%d MB）", "Text recognition module: installed (%d MB)",
  "文字認識モジュール: インストール済み (%d MB)", "텍스트 인식 모듈: 설치됨 (%d MB)", "Module de reconnaissance de texte : installé (%d Mo)",
  "Texterkennungsmodul: installiert (%d MB)", "Módulo de reconocimiento de texto: instalado (%d MB)")
X(O_INSTALL_BTN, "下载并安装", "下載並安裝", "Download and install", "ダウンロードして導入", "다운로드 및 설치", "Télécharger et installer",
  "Laden und installieren", "Descargar e instalar")
X(O_CANCEL_BTN, "取消", "取消", "Cancel", "キャンセル", "취소", "Annuler", "Abbrechen", "Cancelar")
X(O_REMOVE_BTN, "删除模块", "移除模組", "Remove", "削除", "제거", "Supprimer", "Entfernen", "Quitar")
X(O_CHECK_FAILED, "下载的文件校验没有通过，请再试一次。", "下載的檔案驗證失敗，請再試一次。", "The download did not pass verification. Try again.",
  "ダウンロードしたファイルを検証できませんでした。もう一度お試しください。", "다운로드한 파일을 확인하지 못했습니다. 다시 시도하세요.",
  "Le fichier téléchargé n'a pas pu être vérifié. Réessayez.",
  "Der Download hat die Prüfung nicht bestanden. Bitte erneut versuchen.",
  "La descarga no superó la verificación. Inténtalo de nuevo.")
X(O_WRITE_FAILED, "无法写入程序所在的文件夹。", "無法寫入程式所在的資料夾。", "Cannot write to the program's folder.", "プログラムのフォルダーに書き込めません。",
  "프로그램 폴더에 쓸 수 없습니다.", "Impossible d'écrire dans le dossier du programme.",
  "In den Programmordner kann nicht geschrieben werden.", "No se puede escribir en la carpeta del programa.")
X(O_HINT,
  "普通识字可使用本机 Windows OCR 语言包。PP-OCRv6 Tiny 是默认模型，支持隐私遮挡；Small 另下载约 30 MiB，增加日文假名识别。两者共用 ONNX Runtime。",
  "一般辨識可使用本機 Windows OCR 語言套件。預設 PP-OCRv6 Tiny 支援隱私遮擋；Small 另需下載約 30 MiB，可辨識日文假名。兩者共用 ONNX Runtime。",
  "Windows OCR can use an installed language. PP-OCRv6 Tiny is the default model and supports privacy masking. Small adds Japanese kana (about 30 MiB). Both share ONNX Runtime.",
  "通常の認識には Windows OCR の言語パックを使用できます。既定の Tiny はプライバシーマスクに対応します。Small は日本語の仮名に対応し、追加で約 30 MiB 必要です。どちらも ONNX Runtime を使用します。",
  "일반 인식에는 Windows OCR 언어 팩을 사용할 수 있습니다. 기본 Tiny는 개인정보 가림을 지원합니다. Small은 일본어 가나를 지원하며 약 30 MiB를 추가로 받습니다. 두 모델은 ONNX Runtime을 공유합니다.",
  "Windows OCR utilise les langues installées. Tiny, le modèle par défaut, permet le masquage des données privées. Small ajoute les kanas japonais (environ 30 Mio). Les deux utilisent ONNX Runtime.",
  "Windows-OCR verwendet installierte Sprachpakete. Tiny ist das Standardmodell und unterstützt das Verpixeln sensibler Daten. Small erkennt zusätzlich japanische Kana (etwa 30 MiB). Beide verwenden ONNX Runtime.",
  "Windows OCR usa los idiomas instalados. Tiny es el modelo predeterminado y permite ocultar datos privados. Small añade kana japonés (unos 30 MiB). Ambos usan ONNX Runtime.")

/* ---- the save dialog (image.S); | stands for the separator between filter parts ---- */
X(SAVE_FILTER,
  "PNG 图片 (*.png)|*.png|JPEG 图片 (*.jpg)|*.jpg;*.jpeg|BMP 图片 (*.bmp)|*.bmp|",
  "PNG 圖片 (*.png)|*.png|JPEG 圖片 (*.jpg)|*.jpg;*.jpeg|BMP 圖片 (*.bmp)|*.bmp|",
  "PNG image (*.png)|*.png|JPEG image (*.jpg)|*.jpg;*.jpeg|BMP image (*.bmp)|*.bmp|",
  "PNG 画像 (*.png)|*.png|JPEG 画像 (*.jpg)|*.jpg;*.jpeg|BMP 画像 (*.bmp)|*.bmp|",
  "PNG 이미지 (*.png)|*.png|JPEG 이미지 (*.jpg)|*.jpg;*.jpeg|BMP 이미지 (*.bmp)|*.bmp|",
  "Image PNG (*.png)|*.png|Image JPEG (*.jpg)|*.jpg;*.jpeg|Image BMP (*.bmp)|*.bmp|",
  "PNG-Bild (*.png)|*.png|JPEG-Bild (*.jpg)|*.jpg;*.jpeg|BMP-Bild (*.bmp)|*.bmp|",
  "Imagen PNG (*.png)|*.png|Imagen JPEG (*.jpg)|*.jpg;*.jpeg|Imagen BMP (*.bmp)|*.bmp|")
X(SAVE_TITLE, "保存截图", "儲存截圖", "Save the capture", "キャプチャを保存", "캡처 저장",
  "Enregistrer la capture", "Aufnahme speichern", "Guardar captura")

/* ---- more of `capture --wait` (CAP_SEL): here at the end, so the numbers of the rows the capture uses stay ---- */
X(CAP_TEXT,
  "已识别文字\n", "已辨識文字\n", "Text recognized\n", "テキストを認識しました\n", "텍스트 인식됨\n",
  "Texte reconnu\n", "Text erkannt\n", "Texto reconocido\n")
X(CAP_LONG,
  "长截图已结束\n", "長截圖已結束\n", "Long screenshot ended\n", "長いスクリーンショットを終了しました\n",
  "긴 스크린샷 종료됨\n", "Capture longue terminée\n", "Lange Aufnahme beendet\n", "Captura larga terminada\n")
X(CAP_CANCELLED,
  "截图已取消\n", "截圖已取消\n", "Capture cancelled\n", "キャプチャをキャンセルしました\n", "캡처 취소됨\n",
  "Capture annulée\n", "Aufnahme abgebrochen\n", "Captura cancelada\n")

/* ---- preferences: opening CapGo for one capture (settings.c) ---- */
X(G_OPEN_CAPTURE,
  "打开即截图，截完退出", "開啟即截圖，截完結束", "Capture on opening, quit when done", "起動したらキャプチャし、終わったら終了",
  "실행하면 캡처하고 끝나면 종료", "Capturer à l'ouverture, puis quitter", "Beim Öffnen aufnehmen, danach beenden",
  "Capturar al abrir y luego salir")
X(G_OPEN_CAPTURE_NOTE,
  "打开 CapGo 就直接截图，截完（贴图也都关掉后）自动退出。\n开机启动的 CapGo 仍然驻留托盘。\n按住 Shift 打开 CapGo 进入首选项。",
  "開啟 CapGo 就直接截圖，截完（貼圖也都關閉後）自動結束。\n開機啟動的 CapGo 仍然常駐系統匣。\n按住 Shift 開啟 CapGo 進入偏好設定。",
  "Opening CapGo now starts a capture; it quits when the capture is done and its pins are closed.\n"
  "Started with Windows, it still stays in the tray.\nHold Shift while opening CapGo for Settings.",
  "CapGo を起動するとすぐキャプチャし、終わると（ピンもすべて閉じたら）終了します。\n"
  "Windows 起動時に実行された CapGo はトレイに残ります。\nShift を押しながら起動すると設定が開きます。",
  "CapGo를 실행하면 바로 캡처하고, 끝나면(고정 이미지도 모두 닫으면) 종료합니다.\n"
  "Windows 시작 시 실행된 CapGo는 트레이에 남습니다.\nShift를 누른 채 실행하면 설정이 열립니다.",
  "Ouvrir CapGo lance une capture ; il se ferme une fois la capture finie et ses épingles fermées.\n"
  "Lancé au démarrage, il reste dans la zone de notification.\nMaintenez Maj en ouvrant CapGo pour les préférences.",
  "Beim Öffnen nimmt CapGo gleich auf und beendet sich, wenn die Aufnahme fertig und ihre Pins geschlossen sind.\n"
  "Mit Windows gestartet, bleibt es im Tray.\nUmschalt beim Öffnen gedrückt halten: Einstellungen.",
  "Abrir CapGo inicia una captura; se cierra al terminarla y cerrar sus imágenes fijadas.\n"
  "Iniciado con Windows, sigue en la bandeja.\nMantén Mayús al abrir CapGo para los ajustes.")

#endif

#if !defined(SETUP) && !defined(CONSOLE)
/* Preferences UI selectively ported from upstream e28a57e. */
X(P_AUDIO, "录制音频", "錄製音訊", "Record audio", "音声を録音", "오디오 녹음", "Enregistrer le son", "Audio aufnehmen", "Grabar audio")
X(C_FILES_GROUP, "保存", "儲存", "Saving", "保存", "저장", "Enregistrement", "Speichern", "Guardado")
X(G_PINS_GROUP, "贴图", "貼圖", "Pinned images", "ピン留め画像", "고정 이미지",
  "Images épinglées", "Angeheftete Bilder", "Imágenes fijadas")
X(G_STARTUP_GROUP, "启动与托盘", "啟動與系統匣", "Startup and tray", "起動とトレイ", "시작 및 트레이",
  "Démarrage et zone de notification", "Start und Infobereich", "Inicio y bandeja")
X(P_APPLY, "应用", "套用", "Apply", "適用", "적용", "Appliquer", "Übernehmen", "Aplicar")
X(P_APPS_HINT, "输入程序文件名，多个程序用竖线分隔。", "輸入程式檔名，多個程式以直線分隔。", "Separate program names with a vertical bar.", "プログラム名を縦線で区切ります。", "프로그램 이름을 세로선으로 구분하세요.", "Séparez les noms par une barre verticale.", "Programmnamen mit einem senkrechten Strich trennen.", "Separe los nombres con una barra vertical.")
X(P_BUILTIN, "内置快捷键", "內建快速鍵", "Built-in shortcuts", "内蔵ショートカット", "내장 단축키", "Raccourcis intégrés", "Integrierte Tastenkürzel", "Atajos integrados")
X(P_CUSTOM, "使用单独的文件夹", "使用獨立的資料夾", "Use a separate folder", "別のフォルダーを使用", "별도 폴더 사용", "Utiliser un dossier distinct", "Eigenen Ordner verwenden", "Usar una carpeta distinta")
X(P_FOLLOW, "跟随截图保存位置", "跟隨截圖儲存位置", "Use the screenshot folder", "スクリーンショットと同じ場所", "스크린샷 폴더 사용", "Utiliser le dossier des captures", "Screenshot-Ordner verwenden", "Usar la carpeta de capturas")
X(P_FORMAT, "复制格式", "複製格式", "Copy format", "コピー形式", "복사 형식", "Format de copie", "Kopierformat", "Formato de copia")
X(P_FPS, "帧率", "影格率", "Frame rate", "フレームレート", "프레임 속도", "Fréquence d’images", "Bildrate", "Fotogramas por segundo")
X(P_GITHUB, "在 GitHub 查看项目", "在 GitHub 檢視專案", "View on GitHub", "GitHub で見る", "GitHub에서 보기", "Voir sur GitHub", "Auf GitHub ansehen", "Ver en GitHub")
X(P_GLOBAL, "全局快捷键", "全域快速鍵", "Global shortcuts", "グローバルショートカット", "전역 단축키", "Raccourcis globaux", "Globale Tastenkürzel", "Atajos globales")
X(P_TOOLBAR, "标注工具栏", "標註工具列", "Annotation toolbar", "注釈ツールバー", "주석 도구 모음",
  "Barre d’annotation", "Anmerkungsleiste", "Barra de anotaciones")
X(P_TOOLBAR_HINT, "拖动行或点击悬停时的上、下箭头可调整顺序；点击右侧快捷键可自定义（Backspace 清除，Delete 恢复默认）；最右侧切换“主栏 / 折叠 / 停用”（关闭折叠时为“显示 / 停用”）。点击上方预览图标可快速定位，主栏的保存固定在取消左侧。更改从下次截图生效。",
  "拖曳列或點擊懸停時的上、下箭頭可調整順序；點擊右側快速鍵可自訂（Backspace 清除，Delete 還原預設）；最右側切換「主列 / 摺疊 / 停用」（關閉摺疊時為「顯示 / 停用」）。點擊上方預覽圖示可快速定位，主列的儲存固定在取消左側。變更從下次截圖生效。",
  "Drag a row or use its hover up/down arrows to reorder. Click a shortcut to customize it (Backspace clears, Delete resets). Pick Bar, More, or Off on the right (Show / Off when folding is off). Click a preview icon to jump to it. Save on the bar stays just before Cancel. Changes apply on the next capture.",
  "行のドラッグやホバー時の上下矢印で順序を変更できます。ショートカットをクリックして編集（Backspace で解除、Delete で既定に戻す）、右側で「表示 / 格納 / オフ」を切り替えます（折りたたみオフ時は「表示 / オフ」）。上のプレビューアイコンから該当項目へ移動できます。バーの保存はキャンセルの直前に固定されます。次の撮影から適用されます。",
  "행을 드래그하거나 호버 시 위/아래 화살표로 순서를 바꿉니다. 단축키를 클릭해 편집하고(Backspace 해제, Delete 기본값 복원), 오른쪽에서 '표시 / 접기 / 끄기'를 선택합니다(접기 해제 시 '표시 / 끄기'). 위 미리보기 아이콘을 클릭하면 해당 항목으로 이동합니다. 기본 도구 모음의 저장은 취소 바로 앞에 고정됩니다. 다음 캡처부터 적용됩니다.",
  "Glissez une ligne ou utilisez ses flèches au survol pour réorganiser. Cliquez sur un raccourci pour le modifier (Retour arrière efface, Suppr réinitialise). Choisissez Barre, Plus ou Masqué à droite (Afficher / Masqué si non replié). Cliquez sur l’aperçu pour y accéder. Sauvegarder reste juste avant Annuler. Effectif à la prochaine capture.",
  "Zum Sortieren ziehen oder Pfeile beim Überfahren nutzen. Auf ein Kürzel klicken zum Anpassen (Rücktaste löscht, Entf setzt zurück); rechts Leiste, Mehr oder Aus wählen (ohne Einklappen: Anzeigen / Aus). Klick auf die Vorschau springt zum Eintrag. Speichern bleibt direkt vor Abbrechen. Gilt ab der nächsten Aufnahme.",
  "Arrastra una fila o usa sus flechas al pasar el cursor para reordenar. Haz clic en un atajo para editarlo (Retroceso borra, Supr restablece). Elige Barra, Más u Oculto a la derecha (Mostrar / Oculto sin contraer). Haz clic en la vista previa para ir al elemento. Guardar queda justo antes de Cancelar. Se aplica en la próxima captura.")
X(P_TOOL_FOLD, "折叠工具栏", "摺疊工具列", "Fold toolbar", "ツールバーを折りたたむ", "도구 모음 접기",
  "Replier la barre d’outils", "Werkzeugleiste einklappen", "Contraer barra de herramientas")
X(P_TOOLBAR_ACTIONS, "右侧功能按钮", "右側功能按鈕", "Right-side actions", "右側の機能ボタン", "오른쪽 기능 버튼",
  "Actions à droite", "Aktionen rechts", "Acciones derechas")
X(P_TOOL_BAR, "主栏", "主列", "Bar", "表示", "표시", "Barre", "Leiste", "Barra")
X(P_TOOL_MORE, "折叠", "摺疊", "More", "格納", "접기", "Plus", "Mehr", "Más")
X(P_TOOL_OFF, "停用", "停用", "Off", "オフ", "끄기", "Masqué", "Aus", "Oculto")
X(P_TOOL_SHOW, "显示", "顯示", "Show", "表示", "표시", "Afficher", "Anzeigen", "Mostrar")
X(P_TOOL_PREVIEW, "实时预览", "即時預覽", "Live preview", "ライブプレビュー", "실시간 미리보기",
  "Aperçu en direct", "Live-Vorschau", "Vista previa")
X(P_TOOL_KEY_HINT,
  "按下快捷键 · Backspace 清除 · Delete 恢复默认 · Esc 取消",
  "按下快速鍵 · Backspace 清除 · Delete 還原預設 · Esc 取消",
  "Press shortcut · Backspace to clear · Delete to reset · Esc to cancel",
  "キーを押してください · Backspace で解除 · Delete で既定 · Esc でキャンセル",
  "단축키 입력 · Backspace 해제 · Delete 기본값 · Esc 취소",
  "Appuyez sur un raccourci · Retour effacer · Suppr réinitialiser · Échap annuler",
  "Kürzel drücken · Rücktaste löschen · Entf zurücksetzen · Esc abbrechen",
  "Pulsa un atajo · Retroceso borrar · Supr restablecer · Esc cancelar")
X(P_TOOL_KEY_CONFLICT,
  "该快捷键已被“%s”占用。",
  "此快速鍵已被「%s」佔用。",
  "This shortcut is already used by \"%s\".",
  "このショートカットは「%s」で使用されています。",
  "이 단축키는 '%s'에서 이미 사용 중입니다.",
  "Ce raccourci est déjà utilisé par « %s ».",
  "Dieses Kürzel wird bereits von „%s“ verwendet.",
  "Este atajo ya está asignado a «%s».")
X(P_TOOL_KEY_RESERVED,
  "该快捷键为截图内置快捷键，无法重新分配。",
  "此快速鍵為截圖內建快速鍵，無法重新指派。",
  "This shortcut is reserved by the capture overlay.",
  "このショートカットはキャプチャの予約キーのため割り当てできません。",
  "이 단축키는 캡처 내장 단축키이므로 변경할 수 없습니다.",
  "Ce raccourci est réservé à l’écran de capture.",
  "Dieses Kürzel ist für die Aufnahmeoberfläche reserviert.",
  "Este atajo está reservado para la pantalla de captura.")
X(P_TOOL_KEY_GLOBAL,
  "注意：该快捷键与全局快捷键相同，截图时可能被全局快捷键优先响应。",
  "注意：此快速鍵與全域快速鍵相同，截圖時可能由全域快速鍵優先回應。",
  "Note: this matches a global shortcut, which may take priority during capture.",
  "注意：グローバルショートカットと同じため、撮影中はグローバル側が優先される場合があります。",
  "참고: 전역 단축키와 동일하여 캡처 중 전역 단축키가 우선 동작할 수 있습니다.",
  "Remarque : ce raccourci coïncide avec un raccourci global qui peut rester prioritaire.",
  "Hinweis: Dieses Kürzel entspricht einem globalen Kürzel, das Vorrang haben kann.",
  "Nota: coincide con un atajo global que puede tener prioridad al capturar.")
X(P_TOOL_KEY_EDIT, "自定义快捷键", "自訂快速鍵", "Customize shortcut", "ショートカットを編集", "단축키 지정",
  "Modifier le raccourci", "Kürzel anpassen", "Personalizar atajo")
X(P_TOOL_KEY_CLEAR, "清除快捷键", "清除快速鍵", "Clear shortcut", "ショートカットを解除", "단축키 해제",
  "Effacer le raccourci", "Kürzel löschen", "Borrar atajo")
X(P_TOOL_KEY_RESET, "恢复默认", "還原預設", "Reset to default", "既定に戻す", "기본값 복원",
  "Réinitialiser", "Zurücksetzen", "Restablecer")
X(P_INTERFACE, "外观", "外觀", "Appearance", "外観", "모양", "Apparence", "Darstellung", "Apariencia")
X(P_PATH_INVALID, "请输入已有文件夹的完整路径。", "請輸入現有資料夾的完整路徑。", "Enter the full path of an existing folder.", "既存フォルダーのフルパスを入力してください。", "기존 폴더의 전체 경로를 입력하세요.", "Saisissez le chemin complet d’un dossier existant.", "Vollständigen Pfad eines vorhandenen Ordners eingeben.", "Introduzca la ruta completa de una carpeta existente.")
X(P_PICKER, "取色器", "取色器", "Color picker", "スポイト", "색상 추출", "Pipette", "Farbpipette", "Cuentagotas")
X(P_PICK_HINT, "单击复制颜色，Esc 退出。", "點一下複製顏色，Esc 離開。", "Click to copy a color. Esc exits.", "クリックで色をコピー、Esc で終了。", "클릭하여 색상을 복사하고 Esc로 종료합니다.", "Cliquez pour copier. Échap pour quitter.", "Klicken kopiert die Farbe. Esc beendet.", "Clic para copiar el color. Esc para salir.")
X(P_PICK_KEYS,"设置取色快捷键","設定取色快速鍵","Set picker shortcut","スポイトのショートカットを設定","색상 추출 단축키 설정","Raccourci de la pipette","Pipettenkürzel festlegen","Configurar atajo de cuentagotas")
X(P_RECORD, "录屏", "錄影", "Recording", "画面録画", "화면 녹화", "Enregistrement", "Aufnahme", "Grabación")
X(P_RECORD_FORMAT, "录制格式", "錄影格式", "Recording format", "録画形式", "녹화 형식", "Format vidéo", "Videoformat", "Formato de vídeo")
X(P_RECORD_KEYS,"设置录屏快捷键","設定錄影快速鍵","Set recording shortcut","録画ショートカットを設定","녹화 단축키 설정","Raccourci d’enregistrement","Aufnahmekürzel festlegen","Configurar atajo de grabación")
X(P_SAVED, "已保存", "已儲存", "Saved", "保存しました", "저장됨", "Enregistré", "Gespeichert", "Guardado")
X(P_UPDATE_PORTABLE, "便携版采用手动更新。退出 CapGo 后，用新版程序替换当前的 EXE 文件。", "免安裝版採用手動更新。結束 CapGo 後，以新版程式替換目前的 EXE 檔案。", "To update the portable version, quit CapGo and replace its executable with the newer version.", "ポータブル版を更新するには、CapGo を終了し、新しい実行ファイルに置き換えてください。", "포터블 버전은 CapGo를 종료한 뒤 실행 파일을 새 버전으로 교체해 업데이트하세요.", "Pour mettre à jour la version portable, quittez CapGo et remplacez son exécutable par la nouvelle version.", "Zum Aktualisieren der portablen Version CapGo beenden und die Programmdatei durch die neue Version ersetzen.", "Para actualizar la versión portable, cierra CapGo y sustituye el ejecutable por la nueva versión.")
X(REC_TRAY_END, "结束录屏", "結束錄影", "Stop recording", "録画を終了", "녹화 종료",
  "Arrêter l’enregistrement", "Aufnahme beenden", "Finalizar la grabación")
X(REC_TRAY_PAUSE, "暂停录屏", "暫停錄影", "Pause recording", "録画を一時停止", "녹화 일시 정지",
  "Mettre l’enregistrement en pause", "Aufnahme pausieren", "Pausar la grabación")
X(REC_TRAY_RESUME, "继续录屏", "繼續錄影", "Resume recording", "録画を再開", "녹화 재개",
  "Reprendre l’enregistrement", "Aufnahme fortsetzen", "Reanudar la grabación")
X(SETTINGS_SAVE_FAILED, "无法保存设置。请确认配置文件可以写入。", "無法儲存設定。請確認設定檔可寫入。",
  "Could not save settings. Check that the settings file is writable.",
  "設定を保存できません。設定ファイルに書き込めるか確認してください。",
  "설정을 저장할 수 없습니다. 설정 파일에 쓰기 가능한지 확인하세요.",
  "Impossible d'enregistrer les préférences. Vérifiez que le fichier est accessible en écriture.",
  "Einstellungen konnten nicht gespeichert werden. Prüfen Sie den Schreibzugriff auf die Datei.",
  "No se pudieron guardar los ajustes. Comprueba que el archivo permite escritura.")
X(TRAY_PINS, "贴图", "貼圖", "Pinned images", "ピン留め画像", "고정 이미지",
  "Images épinglées", "Angeheftete Bilder", "Imágenes fijadas")
X(C_CLI_CAPTURE,
  "允许命令行无交互采集", "允許命令列無互動擷取", "Allow headless CLI capture", "コマンドラインの直接取得を許可",
  "명령줄 직접 캡처 허용", "Autoriser la capture CLI directe", "Direkte CLI-Aufnahme erlauben",
  "Permitir captura CLI sin interacción")
X(C_CLI_CAPTURE_NOTE,
  "允许命令行直接截取、识别、隐私打码、录屏或自动滚动（--full / --window / --rect）。关闭后仅允许 --wait 人工框选与 --image 本地图片处理。",
  "允許命令列直接擷取、辨識、隱私打碼、錄影或自動捲動（--full / --window / --rect）。關閉後僅允許 --wait 人工框選與 --image 本機圖片處理。",
  "Allows CLI commands to capture, OCR, redact, record, or scroll directly (--full / --window / --rect). When off, only --wait and --image remain allowed.",
  "コマンドラインから全画面・ウィンドウ・範囲の直接取得・OCR・マスク・録画・スクロールを許可します。無効時は --wait と --image のみ許可されます。",
  "명령줄에서 직접 캡처·OCR·가리기·녹화·스크롤을 실행하도록 허용합니다(--full / --window / --rect). 끄면 --wait 및 --image만 허용됩니다.",
  "Autorise la capture, l’OCR, le masquage, l’enregistrement ou le défilement CLI sans interaction. Désactivé, seuls --wait et --image restent permis.",
  "Erlaubt direkte CLI-Aufnahmen, OCR, Schwärzung, Videoaufnahme und Scroll-Captures. Ausgeschaltet bleiben nur --wait und --image erlaubt.",
  "Permite capturar, OCR, censurar, grabar o hacer captura con desplazamiento sin interacción. Desactivado, solo se permiten --wait e --image.")
X(TAB_AGENT, "AI Agent", "AI Agent", "AI Agent", "AI Agent", "AI Agent", "AI Agent", "AI Agent", "AI Agent")
X(AG_PERM_HEAD,
  "权限与安全", "權限與安全", "Permissions", "権限とセキュリティ", "권한 및 보안", "Autorisations", "Berechtigungen", "Permisos")
X(AG_CLI_HEAD,
  "命令行工具 (CLI)", "命令列工具 (CLI)", "Command-line tool (CLI)", "コマンドラインツール (CLI)", "명령줄 도구 (CLI)",
  "Outil en ligne de commande (CLI)", "Befehlszeilentool (CLI)", "Herramienta CLI")
X(AG_PATH_IN,
  "状态：已加入用户 PATH（可在终端直接运行 CapGo.com）",
  "狀態：已加入使用者 PATH（可在終端機直接執行 CapGo.com）",
  "Status: Added to user PATH (run CapGo.com from any new terminal)",
  "状態：ユーザー PATH に追加済み（新しい端末から CapGo.com を実行可能）",
  "상태: 사용자 PATH에 추가됨 (새 터미널에서 CapGo.com 실행 가능)",
  "État : ajouté au PATH utilisateur (CapGo.com utilisable dans tout terminal)",
  "Status: Im Benutzer-PATH (CapGo.com in neuem Terminal verfügbar)",
  "Estado: En el PATH de usuario (ejecuta CapGo.com en cualquier terminal)")
X(AG_PATH_OUT,
  "状态：未加入用户 PATH", "狀態：未加入使用者 PATH", "Status: Not in user PATH", "状態：ユーザー PATH に未追加",
  "상태: 사용자 PATH에 없음", "État : absent du PATH utilisateur", "Status: Nicht im Benutzer-PATH",
  "Estado: No está en el PATH de usuario")
X(AG_PATH_MISSING,
  "状态：当前目录未找到 CapGo.com", "狀態：目前資料夾找不到 CapGo.com", "Status: CapGo.com not found in this folder",
  "状態：このフォルダーに CapGo.com がありません", "상태: 이 폴더에 CapGo.com이 없습니다",
  "État : CapGo.com introuvable dans ce dossier", "Status: CapGo.com in diesem Ordner nicht gefunden",
  "Estado: No se encuentra CapGo.com en esta carpeta")
X(AG_PATH_ADD,
  "添加到 PATH", "加入 PATH", "Add to PATH", "PATH に追加", "PATH에 추가", "Ajouter au PATH", "Zum PATH hinzufügen", "Añadir al PATH")
X(AG_PATH_REMOVE,
  "移出 PATH", "移出 PATH", "Remove from PATH", "PATH から削除", "PATH에서 제거", "Retirer du PATH", "Aus PATH entfernen", "Quitar del PATH")
X(AG_PATH_ADDED,
  "已添加到用户 PATH（新开终端即可使用 CapGo.com）。", "已加入使用者 PATH（新開終端機即可使用 CapGo.com）。",
  "Added to user PATH. Open a new terminal to use CapGo.com.", "ユーザー PATH に追加しました（新しい端末から有効）。",
  "사용자 PATH에 추가되었습니다. 새 터미널에서 CapGo.com을 사용하세요.", "Ajouté au PATH utilisateur (effectif dans un nouveau terminal).",
  "Zum Benutzer-PATH hinzugefügt (gilt für neue Terminals).", "Añadido al PATH de usuario (abre una terminal nueva para usarlo).")
X(AG_PATH_REMOVED,
  "已从用户 PATH 移除。", "已從使用者 PATH 移除。", "Removed from user PATH.", "ユーザー PATH から削除しました。",
  "사용자 PATH에서 제거되었습니다.", "Retiré du PATH utilisateur.", "Aus dem Benutzer-PATH entfernt.", "Quitado del PATH de usuario.")
X(AG_PATH_FAILED,
  "无法更新用户环境变量 PATH。", "無法更新使用者環境變數 PATH。", "Could not update user PATH.", "ユーザー PATH を更新できません。",
  "사용자 PATH 환경 변수를 업데이트하지 못했습니다.", "Impossible de mettre à jour le PATH utilisateur.",
  "Benutzer-PATH konnte nicht aktualisiert werden.", "No se pudo actualizar el PATH de usuario.")
X(AG_COPY_TEST,
  "复制测试命令", "複製測試指令", "Copy test command", "テストコマンドをコピー", "테스트 명령 복사",
  "Copier la commande", "Testbefehl kopieren", "Copiar comando de prueba")
X(AG_SKILL_HEAD,
  "Agent Skill 安装", "Agent Skill 安裝", "Agent Skill installation", "Agent Skill インストール", "Agent Skill 설치",
  "Installation d’Agent Skill", "Agent-Skill-Installation", "Instalación de Agent Skill")
X(AG_SKILL_HINT,
  "切换开关即可将内置 SKILL.md 直接安装到对应 Agent 全局目录，无需 Node.js。",
  "切換開關即可將內建 SKILL.md 直接安裝至對應 Agent 全域目錄，無需 Node.js。",
  "Toggle a switch to install or remove the bundled SKILL.md for each AI agent, with no Node.js needed.",
  "スイッチを切り替えると、内蔵 SKILL.md を各 Agent のグローバルフォルダーへ直接導入・削除できます（Node.js 不要）。",
  "스위치를 켜거나 꺼서 내장된 SKILL.md를 각 에이전트 전역 폴더에 바로 설치하거나 제거합니다(Node.js 불필요).",
  "Activez un interrupteur pour installer ou supprimer le fichier SKILL.md intégré dans le dossier global de chaque agent, sans Node.js.",
  "Schalter umlegen, um die integrierte SKILL.md für den jeweiligen Agent global zu installieren oder zu entfernen (ohne Node.js).",
  "Activa un interruptor para instalar o quitar el archivo SKILL.md integrado en la carpeta global de cada agente, sin Node.js.")
X(AG_SKILL_UNIVERSAL,
  "通用 (.agents)", "通用 (.agents)", "Universal (.agents)", "汎用 (.agents)", "공용 (.agents)",
  "Universel (.agents)", "Universell (.agents)", "Universal (.agents)")
X(AG_INSTALL_ALL,
  "全部安装 / 更新", "全部安裝 / 更新", "Install / update all", "すべて導入 / 更新", "모두 설치 / 업데이트",
  "Tout installer / mettre à jour", "Alle installieren / aktualisieren", "Instalar / actualizar todo")
X(AG_COPY_NPX,
  "复制 npx 命令", "複製 npx 指令", "Copy npx command", "npx コマンドをコピー", "npx 명령 복사",
  "Copier la commande npx", "npx-Befehl kopieren", "Copiar comando npx")
X(AG_COPIED,
  "已复制到剪贴板", "已複製到剪貼簿", "Copied to the clipboard", "クリップボードにコピーしました", "클립보드에 복사됨",
  "Copié dans le presse-papiers", "In die Zwischenablage kopiert", "Copiado al portapapeles")
X(AG_SKILL_INSTALLED,
  "已安装 %s Skill：%s", "已安裝 %s Skill：%s", "Installed %s skill: %s", "%s Skill をインストールしました：%s",
  "%s Skill 설치됨: %s", "Skill %s installé : %s", "%s-Skill installiert: %s", "Skill de %s instalada: %s")
X(AG_SKILL_REMOVED,
  "已卸载 %s Skill", "已移除 %s Skill", "Removed %s skill", "%s Skill を削除しました",
  "%s Skill 제거됨", "Skill %s supprimé", "%s-Skill entfernt", "Skill de %s eliminada")
X(AG_SKILL_FAILED,
  "更新 %s Skill 失败，请检查目录权限。", "更新 %s Skill 失敗，請檢查資料夾權限。",
  "Failed to update %s skill. Check folder permissions.", "%s Skill の更新に失敗しました。権限を確認してください。",
  "%s Skill을 업데이트하지 못했습니다. 폴더 권한을 확인하세요.", "Échec de la mise à jour du skill %s.",
  "Aktualisierung des %s-Skills fehlgeschlagen.", "No se pudo actualizar la skill de %s.")
X(AG_ALL_DONE,
  "已安装或更新全部 %d 个 Agent Skill。", "已安裝或更新全部 %d 個 Agent Skill。",
  "Installed or updated all %d Agent Skills.", "全 %d 個の Agent Skill を導入または更新しました。",
  "모든 %d개 Agent Skill을 설치하거나 업데이트했습니다.", "Les %d Agent Skills ont été installés ou mis à jour.",
  "Alle %d Agent-Skills installiert oder aktualisiert.", "Se instalaron o actualizaron las %d Agent Skills.")
X(AG_SKILL_COUNT,
  "已安装 %d / %d", "已安裝 %d / %d",
  "Installed %d / %d", "導入済み %d / %d",
  "설치됨 %d / %d", "Installés : %d / %d",
  "Installiert: %d / %d", "Instaladas: %d / %d")
X(TR_DEFAULT_BADGE,
  "默认", "預設", "Default", "既定", "기본", "Défaut", "Standard", "Predeterminado")
X(TR_UNSAVED_BADGE,
  "未保存", "未儲存", "Unsaved", "未保存", "미저장", "Non enregistré", "Ungespeichert", "Sin guardar")
X(TR_CONFIG_HEAD,
  "服务配置", "服務設定", "Service configuration", "サービス設定",
  "서비스 설정", "Configuration du service", "Dienstkonfiguration", "Configuración del servicio")
X(TR_LANG_HEAD,
  "默认语言与快捷键", "預設語言與快速鍵", "Languages & shortcuts", "言語とショートカット",
  "언어 및 단축키", "Langues et raccourcis", "Sprachen & Tastenkürzel", "Idiomas y atajos")
X(TR_SRC_LANG,
  "默认源语言", "預設來源語言", "Default source", "既定の原文言語",
  "기본 원문 언어", "Langue source", "Quellsprache", "Idioma de origen")
X(TR_DST_LANG,
  "默认目标语言", "預設目標語言", "Default target", "既定の訳文言語",
  "기본 대상 언어", "Langue cible", "Zielsprache", "Idioma de destino")
X(TR_KEYS_LINK,
  "设置翻译快捷键", "設定翻譯快速鍵", "Set translation shortcuts", "翻訳ショートカットを設定",
  "번역 단축키 설정", "Raccourcis de traduction", "Übersetzungskürzel festlegen", "Configurar atajos de traducción")
X(TR_ADV_OPTIONS,
  "高级选项 (JSON)", "進階選項 (JSON)", "Advanced options (JSON)", "詳細設定 (JSON)",
  "고급 옵션 (JSON)", "Options avancées (JSON)", "Erweiterte Optionen (JSON)", "Opciones avanzadas (JSON)")
X(TR_ENDPOINT_PREFIX,
  "实际请求：%s", "實際請求：%s", "Request URL: %s", "送信先: %s",
  "요청 URL: %s", "URL : %s", "Anfrage-URL: %s", "URL: %s")
X(TR_GOOGLE_SUB,
  "免费在线 · 无需密钥", "免費線上 · 無需金鑰", "Free online · No key needed", "無料オンライン · キー不要",
  "무료 온라인 · 키 불필요", "Gratuit en ligne · Sans clé", "Kostenlos online · Ohne Schlüssel", "Gratis en línea · Sin clave")
X(TR_OFFLINE_SUB,
  "本地离线 · 不联网", "本機離線 · 不連網", "Local offline · No internet", "ローカルオフライン",
  "로컬 오프라인", "Local hors ligne", "Lokal offline", "Local sin conexión")
X(TR_KEY_SAVED_SHORT,
  "已保存加密密钥", "已儲存加密金鑰", "Encrypted key saved", "暗号化キー保存済み",
  "암호화된 키 저장됨", "Clé chiffrée enregistrée", "Schlüssel gespeichert", "Clave cifrada guardada")
X(TR_KEY_WILL_CLEAR,
  "保存后将清除已保存密钥", "儲存後將清除已儲存金鑰", "Saved key will be cleared on save", "保存時にキーを削除します",
  "저장 시 키가 삭제됩니다", "Clé supprimée à l’enregistrement", "Schlüssel wird beim Speichern gelöscht", "Se borrará al guardar")
X(TR_KEEP_KEY_BTN,
  "保留密钥", "保留金鑰", "Keep key", "キーを保持", "키 유지", "Conserver la clé", "Schlüssel behalten", "Conservar clave")

#endif

#ifndef SETUP
/* Translation helpers shared by GUI and CLI. */
X(TR_PIC_ORIGINAL, "原图", "原圖", "Original image", "元画像", "원본 이미지", "Image originale", "Originalbild", "Imagen original")
X(TR_PIC_RESULT, "译图", "譯圖", "Translated image", "翻訳画像", "번역 이미지", "Image traduite", "Übersetztes Bild", "Imagen traducida")
X(TR_PIC_COPY, "复制当前图", "複製目前圖片", "Copy shown image", "表示画像をコピー", "현재 이미지 복사", "Copier l’image affichée", "Angezeigtes Bild kopieren", "Copiar imagen visible")
X(TR_PIC_SAVE, "保存当前图", "儲存目前圖片", "Save shown image", "表示画像を保存", "현재 이미지 저장", "Enregistrer l’image", "Angezeigtes Bild speichern", "Guardar imagen visible")
X(TR_PIC_PIN, "贴出当前图", "貼出目前圖片", "Pin shown image", "表示画像をピン留め", "현재 이미지 고정", "Épingler l’image", "Angezeigtes Bild anheften", "Fijar imagen visible")
X(TR_PARA_ERROR, "段落分组失败。请检查 ocr 目录中的 line2para 模型；首次在线译图需要联网下载。", "段落分組失敗。請檢查 ocr 目錄中的 line2para 模型；首次線上譯圖需要連網下載。", "Paragraph grouping failed. Check the line2para model in the ocr folder. First-time online image translation downloads it.", "段落のグループ化に失敗しました。ocr フォルダーの line2para モデルを確認してください。初回のオンライン画像翻訳時にダウンロードします。", "단락 그룹화에 실패했습니다. ocr 폴더의 line2para 모델을 확인하세요. 온라인 이미지 번역을 처음 사용할 때 다운로드합니다.", "Échec du regroupement. Vérifiez le modèle line2para du dossier ocr. La première traduction d’image en ligne le télécharge.", "Absatzgruppierung fehlgeschlagen. Prüfen Sie das line2para-Modell im Ordner ocr. Die erste Online-Bildübersetzung lädt es herunter.", "Error al agrupar párrafos. Compruebe el modelo line2para en la carpeta ocr. Se descarga con la primera traducción de imágenes en línea.")
X(TR_PIC_LAYOUT, "译文无法完整放入原文字框，已保留文本译文；未生成译图。", "譯文無法完整放入原文字框，已保留文字譯文；未產生譯圖。", "Translation does not fit the original boxes. Text is available; no image was generated.", "訳文が元の枠に収まりません。テキスト訳を表示し、画像は生成しません。", "번역이 원래 영역에 맞지 않습니다. 텍스트만 표시합니다.", "La traduction dépasse les cadres. Le texte reste disponible, sans image.", "Übersetzung passt nicht in die Textfelder. Text verfügbar, kein Bild erzeugt.", "La traducción no cabe. El texto está disponible; no se generó imagen.")
X(TR_PIC_SAVE_ERROR, "图片保存失败。", "圖片儲存失敗。", "Could not save the image.", "画像を保存できません。", "이미지를 저장하지 못했습니다.", "Impossible d’enregistrer l’image.", "Bild konnte nicht gespeichert werden.", "No se pudo guardar la imagen.")
X(TR_OFFLINE_NAME, "离线翻译（Bergamot）", "離線翻譯（Bergamot）", "Offline (Bergamot)", "オフライン（Bergamot）", "오프라인 (Bergamot)", "Hors ligne (Bergamot)", "Offline (Bergamot)", "Sin conexión (Bergamot)")
X(TR_OFFLINE_GET, "安装所需离线包", "安裝所需離線包", "Install language packs", "言語パックを導入", "언어 팩 설치", "Installer les langues", "Sprachpakete installieren", "Instalar idiomas")
X(TR_OFFLINE_NOTICE, "离线翻译不联网；安装语言包需要网络。", "離線翻譯不連網；安裝語言包需要網路。", "Translation stays offline; installing language packs needs a connection.", "翻訳はオフライン。言語パックの導入には接続が必要です。", "번역은 오프라인이며 언어 팩 설치에는 연결이 필요합니다.", "Traduction hors ligne ; connexion requise pour installer les langues.", "Übersetzung offline; Installation benötigt Internet.", "Traducción sin conexión; instalar idiomas requiere Internet.")
X(TR_OFFLINE_MISSING, "离线引擎或语言包缺失、损坏。请选择明确源语言并安装所需离线包。", "離線引擎或語言包缺失、損壞。請指定來源語言並安裝離線包。", "Offline engine or models missing/damaged. Select a source language and install the required packs.", "エンジンまたは言語パックが未導入・破損。原文言語を選んで導入してください。", "오프라인 엔진 또는 모델이 없거나 손상되었습니다. 원문 언어를 선택하고 설치하세요.", "Moteur ou modèles absents/endommagés. Choisissez la langue source et installez les packs.", "Offline-Modul fehlt oder ist beschädigt. Ausgangssprache wählen und Pakete installieren.", "Falta el motor o los modelos, o están dañados. Elige idioma e instala los paquetes.")
X(TR_OFFLINE_LANGUAGE, "离线翻译需选择具体且不同的源语言和目标语言。支持中英日韩法德西俄。", "離線翻譯需指定不同的來源與目標語言。支援中英日韓法德西俄。", "Offline translation requires distinct explicit source/target languages: Chinese, English, Japanese, Korean, French, German, Spanish or Russian.", "オフラインでは異なる原文・訳文言語を指定してください（中英日韓仏独西露）。", "오프라인 번역은 서로 다른 원문·대상 언어가 필요합니다 (중영일한불독서러).", "Choisissez deux langues distinctes : chinois, anglais, japonais, coréen, français, allemand, espagnol ou russe.", "Zwei verschiedene Sprachen wählen: Chinesisch, Englisch, Japanisch, Koreanisch, Französisch, Deutsch, Spanisch oder Russisch.", "Elige dos idiomas distintos: chino, inglés, japonés, coreano, francés, alemán, español o ruso.")
X(TR_OFFLINE_FAILED, "离线引擎执行失败或超时，请检查语言包和 CPU 兼容性。", "離線引擎執行失敗或逾時，請檢查語言包及 CPU 相容性。", "Offline engine failed or timed out. Check models and CPU compatibility.", "オフライン処理失敗・時間切れ。モデルと CPU 互換性を確認してください。", "오프라인 엔진 실패 또는 시간 초과. 모델과 CPU 호환성을 확인하세요.", "Échec ou délai dépassé. Vérifiez modèles et compatibilité CPU.", "Offline-Fehler oder Zeitüberschreitung. Modelle und CPU-Kompatibilität prüfen.", "Fallo o tiempo agotado. Comprueba modelos y compatibilidad de CPU.")
X(TR_OFFLINE_INSTALL_ERROR, "离线包安装失败，请检查网络、磁盘权限和可用空间。", "離線包安裝失敗，請檢查網路、磁碟權限與空間。", "Pack installation failed. Check connection, write access and free space.", "導入失敗。接続、書込み権限、空き容量を確認してください。", "설치 실패. 연결, 쓰기 권한 및 여유 공간을 확인하세요.", "Installation échouée. Vérifiez connexion, droits et espace libre.", "Installation fehlgeschlagen. Netzwerk, Schreibrechte und Speicherplatz prüfen.", "Instalación fallida. Comprueba conexión, permisos y espacio.")
X(TR_OFFLINE_INSTALLING, "正在下载并校验离线包，可取消；首次可能需数分钟。", "正在下載並驗證離線包，可取消；首次可能需數分鐘。", "Downloading and verifying packs; cancel anytime. First installation may take several minutes.", "パックを取得・検証中。取消可能。初回は数分かかる場合があります。", "팩 다운로드 및 검증 중. 취소할 수 있으며 처음에는 몇 분 걸릴 수 있습니다.", "Téléchargement et vérification. Annulation possible ; première installation parfois longue.", "Pakete werden geladen und geprüft. Abbruch möglich; Erstinstallation kann Minuten dauern.", "Descargando y verificando paquetes. Puedes cancelar; puede tardar varios minutos.")
X(TR_OFFLINE_INSTALLED, "离线包已就绪，可以开始翻译。", "離線包已就緒，可以開始翻譯。", "Offline packs ready. You can translate now.", "オフライン翻訳の準備ができました。", "오프라인 팩이 준비되었습니다.", "Packs prêts. Vous pouvez traduire.", "Offline-Pakete bereit. Übersetzung kann starten.", "Paquetes listos. Ya puedes traducir.")
X(TR_CLIPBOARD, "翻译剪贴板", "翻譯剪貼簿", "Translate clipboard", "クリップボードを翻訳", "클립보드 번역", "Traduire le presse-papiers", "Zwischenablage übersetzen", "Traducir portapapeles")
X(TR_CAPTURE, "截图翻译", "截圖翻譯", "Translate screen region", "範囲を翻訳", "화면 영역 번역", "Traduire une zone", "Bildschirmbereich übersetzen", "Traducir región de pantalla")
X(TR_CLIP_EMPTY, "无法读取剪贴板文字，或剪贴板中没有文字。", "無法讀取剪貼簿文字，或剪貼簿中沒有文字。", "Clipboard text is empty or unavailable.", "クリップボードにテキストがないか、読み取れません。", "클립보드 텍스트가 없거나 읽을 수 없습니다.", "Le texte du presse-papiers est vide ou inaccessible.", "Zwischenablage enthält keinen lesbaren Text.", "El texto del portapapeles está vacío o no disponible.")
X(TR_INPUT_ERROR, "无法读取输入：标准输入须为 UTF-8；图片须可读取且有可用 OCR。输入不能含空字符或超过 16000 字。", "無法讀取輸入：標準輸入須為 UTF-8；圖片須可讀取且有可用 OCR。輸入不得含空字元或超過 16000 字。", "Cannot read input: stdin must be UTF-8; images require OCR. No embedded NUL; maximum 16000 characters.", "入力を読み取れません。標準入力は UTF-8、画像には OCR が必要です。NUL 不可、最大16000文字。", "입력을 읽을 수 없습니다. 표준 입력은 UTF-8, 이미지는 OCR이 필요합니다. NUL 금지, 최대 16000자.", "Lecture impossible : entrée UTF-8, OCR requis pour les images. Aucun NUL, 16000 caractères maximum.", "Eingabe nicht lesbar: UTF-8 für stdin, OCR für Bilder. Kein NUL, höchstens 16000 Zeichen.", "No se puede leer: entrada UTF-8; las imágenes requieren OCR. Sin NUL, máximo 16000 caracteres.")
X(TR_USAGE,
  "翻译用法（Ctrl+C 取消；--capture 仅启动截图界面）：\n  CapGo translate [--window | --capture] [--json]\n  CapGo translate --text \"Hello\" [--from auto] [--to zh-CN] [--service 0] [--json]\n  CapGo translate --clipboard [--to zh-CN] [--service 0] [--json]\n  CapGo translate (--stdin | --image file.png) [--from auto] [--to zh-CN] [--service 0] [--json]\n  CapGo translate --list [--json]\n  CapGo translate --install-offline --from en --to zh-CN [--json]\n  CapGo translate --text \"Hello\" --service offline --from en --to zh-CN [--json]\n",
  "翻譯用法（Ctrl+C 取消；--capture 僅啟動截圖介面）：\n  CapGo translate [--window | --capture] [--json]\n  CapGo translate --text \"Hello\" [--from auto] [--to zh-CN] [--service 0] [--json]\n  CapGo translate --clipboard [--to zh-CN] [--service 0] [--json]\n  CapGo translate (--stdin | --image file.png) [--from auto] [--to zh-CN] [--service 0] [--json]\n  CapGo translate --list [--json]\n  CapGo translate --install-offline --from en --to zh-CN [--json]\n  CapGo translate --text \"Hello\" --service offline --from en --to zh-CN [--json]\n",
  "Translation (Ctrl+C cancels; --capture opens the capture UI):\n  CapGo translate [--window | --capture] [--json]\n  CapGo translate --text \"Hello\" [--from auto] [--to zh-CN] [--service 0] [--json]\n  CapGo translate --clipboard [--to zh-CN] [--service 0] [--json]\n  CapGo translate (--stdin | --image file.png) [--from auto] [--to zh-CN] [--service 0] [--json]\n  CapGo translate --list [--json]\n  CapGo translate --install-offline --from en --to zh-CN [--json]\n  CapGo translate --text \"Hello\" --service offline --from en --to zh-CN [--json]\n",
  "翻訳（Ctrl+C で取消。--capture は選択画面を開きます）:\n  CapGo translate [--window | --capture] [--json]\n  CapGo translate --text \"Hello\" [--from auto] [--to zh-CN] [--service 0] [--json]\n  CapGo translate --clipboard [--to zh-CN] [--service 0] [--json]\n  CapGo translate (--stdin | --image file.png) [--from auto] [--to zh-CN] [--service 0] [--json]\n  CapGo translate --list [--json]\n  CapGo translate --install-offline --from en --to zh-CN [--json]\n  CapGo translate --text \"Hello\" --service offline --from en --to zh-CN [--json]\n",
  "번역 (Ctrl+C 취소, --capture는 캡처 화면 열기):\n  CapGo translate [--window | --capture] [--json]\n  CapGo translate --text \"Hello\" [--from auto] [--to zh-CN] [--service 0] [--json]\n  CapGo translate --clipboard [--to zh-CN] [--service 0] [--json]\n  CapGo translate (--stdin | --image file.png) [--from auto] [--to zh-CN] [--service 0] [--json]\n  CapGo translate --list [--json]\n  CapGo translate --install-offline --from en --to zh-CN [--json]\n  CapGo translate --text \"Hello\" --service offline --from en --to zh-CN [--json]\n",
  "Traduction (Ctrl+C annule ; --capture ouvre la capture) :\n  CapGo translate [--window | --capture] [--json]\n  CapGo translate --text \"Hello\" [--from auto] [--to zh-CN] [--service 0] [--json]\n  CapGo translate --clipboard [--to zh-CN] [--service 0] [--json]\n  CapGo translate (--stdin | --image file.png) [--from auto] [--to zh-CN] [--service 0] [--json]\n  CapGo translate --list [--json]\n  CapGo translate --install-offline --from en --to zh-CN [--json]\n  CapGo translate --text \"Hello\" --service offline --from en --to zh-CN [--json]\n",
  "Übersetzung (Ctrl+C bricht ab; --capture öffnet die Auswahl):\n  CapGo translate [--window | --capture] [--json]\n  CapGo translate --text \"Hello\" [--from auto] [--to zh-CN] [--service 0] [--json]\n  CapGo translate --clipboard [--to zh-CN] [--service 0] [--json]\n  CapGo translate (--stdin | --image file.png) [--from auto] [--to zh-CN] [--service 0] [--json]\n  CapGo translate --list [--json]\n  CapGo translate --install-offline --from en --to zh-CN [--json]\n  CapGo translate --text \"Hello\" --service offline --from en --to zh-CN [--json]\n",
  "Traducción (Ctrl+C cancela; --capture abre la captura):\n  CapGo translate [--window | --capture] [--json]\n  CapGo translate --text \"Hello\" [--from auto] [--to zh-CN] [--service 0] [--json]\n  CapGo translate --clipboard [--to zh-CN] [--service 0] [--json]\n  CapGo translate (--stdin | --image file.png) [--from auto] [--to zh-CN] [--service 0] [--json]\n  CapGo translate --list [--json]\n  CapGo translate --install-offline --from en --to zh-CN [--json]\n  CapGo translate --text \"Hello\" --service offline --from en --to zh-CN [--json]\n")

X(TR_TRANSLATE, "翻译", "翻譯", "Translate", "翻訳", "번역", "Traduire", "Übersetzen", "Traducir")
X(TR_REGION, "Azure 区域", "Azure 區域", "Azure region", "Azure リージョン", "Azure 지역", "Région Azure", "Azure-Region", "Región de Azure")
X(TR_CHECK_FIELD, "请检查「%s」。", "請檢查「%s」。", "Check the %s field.", "「%s」を確認してください。", "‘%s’ 항목을 확인하세요.", "Vérifiez le champ « %s ».", "Bitte das Feld „%s“ prüfen.", "Revisa el campo «%s».")
X(TR_YOUDAO_APP_ID, "应用 ID（appKey）", "應用程式 ID（appKey）", "Application ID (appKey)", "アプリ ID（appKey）", "앱 ID (appKey)", "ID d’application (appKey)", "Anwendungs-ID (appKey)", "ID de aplicación (appKey)")
X(TR_BAIDU_APPID, "APPID", "APPID", "APPID", "APPID", "APPID", "APPID", "APPID", "APPID")
X(TR_YOUDAO_BUILTIN, "有道翻译", "有道翻譯", "Youdao Translate", "有道翻訳", "유다오 번역", "Youdao Traduction", "Youdao Übersetzer", "Traductor de Youdao")
X(TR_MICROSOFT_BUILTIN, "微软翻译", "微軟翻譯", "Microsoft Translator", "Microsoft 翻訳", "Microsoft 번역기", "Traducteur Microsoft", "Microsoft Übersetzer", "Traductor de Microsoft")
X(TR_YOUDAO_NAME, "有道智云", "有道智雲", "Youdao", "Youdao", "Youdao", "Youdao", "Youdao", "Youdao")
X(TR_BAIDU_NAME, "百度翻译", "百度翻譯", "Baidu Translate", "Baidu 翻訳", "Baidu 번역", "Baidu Traduction", "Baidu Übersetzer", "Baidu Traductor")
X(TR_ADD_PROVIDER, "添加服务…", "新增服務…", "Add service…", "サービスを追加…", "서비스 추가…", "Ajouter un service…", "Dienst hinzufügen…", "Añadir servicio…")
X(TR_SERVICES_LABEL, "翻译服务", "翻譯服務", "Translation services", "翻訳サービス", "번역 서비스", "Services de traduction", "Übersetzungsdienste", "Servicios de traducción")
X(TR_SERVICE_NOTICE, "执行翻译时，原文会发送至所选服务。", "執行翻譯時，原文會傳送至所選服務。", "Text is sent to the selected service only when you translate.", "翻訳を実行すると選択したサービスに原文を送信します。", "번역할 때만 선택한 서비스에 원문을 보냅니다.", "Le texte est envoyé au service choisi lorsque vous lancez la traduction.", "Text wird erst beim Übersetzen an den gewählten Dienst gesendet.", "El texto se envía al servicio elegido al iniciar la traducción.")
X(TR_ORIGINAL, "原文", "原文", "Original", "原文", "원문", "Original", "Original", "Original")
X(TR_RESULT, "译文", "譯文", "Translation", "訳文", "번역문", "Traduction", "Übersetzung", "Traducción")
X(TR_COPY_RESULT, "复制译文", "複製譯文", "Copy translation", "訳文をコピー", "번역 복사", "Copier la traduction", "Übersetzung kopieren", "Copiar traducción")
X(TR_AUTO, "自动检测", "自動偵測", "Detect language", "自動検出", "자동 감지", "Détecter la langue", "Sprache erkennen", "Detectar idioma")
X(TR_CANCEL, "取消", "取消", "Cancel", "キャンセル", "취소", "Annuler", "Abbrechen", "Cancelar")
X(TR_CANCELLED, "已取消。", "已取消。", "Cancelled.", "キャンセルしました。", "취소되었습니다.", "Annulé.", "Abgebrochen.", "Cancelado.")
X(TR_NETWORK, "连接失败或超时，请检查地址和网络。", "連線失敗或逾時，請檢查位址與網路。", "Connection failed or timed out. Check the URL and network.", "接続に失敗またはタイムアウトしました。URL とネットワークを確認してください。", "연결 실패 또는 시간 초과입니다. URL과 네트워크를 확인하세요.", "Échec de connexion ou délai dépassé. Vérifiez l’URL et le réseau.", "Verbindung fehlgeschlagen oder Zeitlimit erreicht. URL und Netzwerk prüfen.", "Conexión fallida o tiempo agotado. Revisa la URL y la red.")
X(TR_HTTP_ERROR, "服务拒绝请求，请检查认证、额度或服务状态。", "服務拒絕請求，請檢查驗證、額度或服務狀態。", "Service rejected the request. Check credentials, quota or service status.", "サービスが要求を拒否しました。認証、利用枠、稼働状況を確認してください。", "서비스가 요청을 거부했습니다. 인증, 할당량 또는 상태를 확인하세요.", "Requête refusée. Vérifiez les identifiants, le quota ou le service.", "Anfrage abgelehnt. Zugangsdaten, Kontingent oder Dienststatus prüfen.", "Solicitud rechazada. Revisa credenciales, cuota o estado del servicio.")
X(TR_PARSE_ERROR, "响应不是有效 JSON，或译文路径不匹配。", "回應不是有效 JSON，或譯文路徑不符。", "Invalid JSON response or translation path mismatch.", "JSON 応答が無効、または訳文のパスが一致しません。", "JSON 응답이 잘못되었거나 번역 경로가 맞지 않습니다.", "Réponse JSON invalide ou chemin de traduction incorrect.", "Ungültige JSON-Antwort oder falscher Übersetzungspfad.", "Respuesta JSON no válida o ruta de traducción incorrecta.")
X(TR_CONFIG_ERROR, "请检查服务名称、地址、模型、认证、超时和 JSON 配置。", "請檢查服務名稱、位址、模型、驗證、逾時與 JSON 設定。", "Check the service name, URL, model, authentication, timeout and JSON options.", "サービス名、URL、モデル、認証、タイムアウト、JSON 設定を確認してください。", "이름, URL, 모델, 인증, 시간 제한 및 JSON 설정을 확인하세요.", "Vérifiez le nom, l’URL, le modèle, l’authentification, le délai et le JSON.", "Name, URL, Modell, Authentifizierung, Zeitlimit und JSON prüfen.", "Revisa nombre, URL, modelo, autenticación, tiempo límite y JSON.")
X(TR_EMPTY, "没有可翻译的文字，或服务返回了空译文。", "沒有可翻譯的文字，或服務傳回空譯文。", "No input text, or the service returned an empty translation.", "原文がないか、サービスが空の訳文を返しました。", "원문이 없거나 빈 번역이 반환되었습니다.", "Texte absent ou traduction vide renvoyée par le service.", "Kein Eingabetext oder leere Übersetzung vom Dienst.", "No hay texto o el servicio devolvió una traducción vacía.")
X(TR_LIMIT, "文本或响应过长。Google 上限 4000 字，自定义服务上限 16000 字。", "文字或回應過長。Google 上限 4000 字，自訂服務上限 16000 字。", "Text or response too long. Google: 4000 characters; custom services: 16000.", "原文または応答が長すぎます。Google は4000文字、カスタムは16000文字まで。", "텍스트 또는 응답이 너무 깁니다. Google 4000자, 사용자 서비스 16000자.", "Texte ou réponse trop long. Google : 4000 caractères ; services personnalisés : 16000.", "Text oder Antwort zu lang. Google: 4000 Zeichen; eigene Dienste: 16000.", "Texto o respuesta demasiado largo. Google: 4000 caracteres; personalizados: 16000.")
X(TR_KEY_ERROR, "无法读取或保存密钥，请在本机重新输入。", "無法讀取或儲存金鑰，請在本機重新輸入。", "Cannot read or save the key. Enter it again on this computer.", "キーを読み書きできません。このPCで再入力してください。", "키를 읽거나 저장할 수 없습니다. 이 컴퓨터에서 다시 입력하세요.", "Impossible de lire ou enregistrer la clé. Saisissez-la à nouveau sur cet ordinateur.", "Schlüssel nicht lesbar oder speicherbar. Auf diesem PC erneut eingeben.", "No se puede leer o guardar la clave. Introdúcela de nuevo en este equipo.")
X(TR_READY, "就绪", "就緒", "Ready", "準備完了", "준비됨", "Prêt", "Bereit", "Listo")
X(TR_CONFIG_CHANGED, "服务配置已更新，请检查所选服务后重新翻译。", "服務設定已更新，請確認所選服務後重新翻譯。", "Service settings changed. Check the selected service and translate again.", "サービス設定が変更されました。選択を確認し、再度翻訳してください。", "서비스 설정이 변경되었습니다. 선택한 서비스를 확인하고 다시 번역하세요.", "Le service a changé. Vérifiez votre sélection et relancez la traduction.", "Diensteinstellungen geändert. Auswahl prüfen und erneut übersetzen.", "La configuración cambió. Revisa el servicio e inicia de nuevo la traducción.")
X(TR_WORKING, "正在翻译…", "正在翻譯…", "Translating…", "翻訳中…", "번역 중…", "Traduction…", "Übersetzen…", "Traduciendo…")
X(TR_SUCCESS, "翻译完成", "翻譯完成", "Translation complete", "翻訳完了", "번역 완료", "Traduction terminée", "Übersetzung fertig", "Traducción completa")
X(TR_TEST_LABEL, "测试服务", "測試服務", "Test service", "接続テスト", "서비스 테스트", "Tester", "Dienst testen", "Probar servicio")
X(TR_ADD_CHAT, "添加 AI 服务", "新增 AI 服務", "Add AI service", "AI を追加", "AI 서비스 추가", "Ajouter une IA", "KI hinzufügen", "Añadir IA")
X(TR_ADD_HTTP, "添加 HTTP", "新增 HTTP", "Add HTTP", "HTTP を追加", "HTTP 추가", "Ajouter HTTP", "HTTP hinzufügen", "Añadir HTTP")
X(TR_DUPLICATE, "复制配置", "複製設定", "Duplicate", "複製", "복제", "Dupliquer", "Duplizieren", "Duplicar")
X(TR_DELETE, "删除服务", "刪除服務", "Delete service", "削除", "서비스 삭제", "Supprimer", "Dienst löschen", "Eliminar")
X(TR_DELETE_CONFIRM, "删除此服务及其保存的密钥？", "刪除此服務與已儲存的金鑰？", "Delete this service and its saved key?", "サービスと保存したキーを削除しますか？", "이 서비스와 저장된 키를 삭제할까요?", "Supprimer ce service et sa clé ?", "Diesen Dienst und seinen Schlüssel löschen?", "¿Eliminar este servicio y su clave?")
X(TR_NAME, "显示名称", "顯示名稱", "Display name", "表示名", "표시 이름", "Nom", "Anzeigename", "Nombre")
X(TR_TYPE, "接口类型", "介面類型", "Protocol", "プロトコル", "프로토콜", "Protocole", "Protokoll", "Protocolo")
X(TR_URL, "地址 / Base URL", "位址 / Base URL", "URL / Base URL", "URL / Base URL", "URL / Base URL", "URL / Base URL", "URL / Base URL", "URL / Base URL")
X(TR_MODEL, "模型名称", "模型名稱", "Model", "モデル", "모델", "Modèle", "Modell", "Modelo")
X(TR_AUTH, "认证方式", "驗證方式", "Authentication", "認証", "인증", "Authentification", "Authentifizierung", "Autenticación")
X(TR_HEADER, "密钥请求头", "金鑰標頭", "API key header", "キーのヘッダー", "API 키 헤더", "En-tête de clé", "API-Schlüssel-Header", "Cabecera de clave")
X(TR_KEY, "密钥（留空保留）", "金鑰（留空保留）", "Key (blank to keep)", "キー（空欄で保持）", "키 (비우면 유지)", "Clé (vide : conserver)", "Schlüssel (leer: behalten)", "Clave (vacía: conservar)")
X(TR_TIMEOUT, "超时（1–300 秒）", "逾時（1–300 秒）", "Timeout (1–300 s)", "制限時間（1–300秒）", "시간 제한 (1–300초)", "Délai (1–300 s)", "Zeitlimit (1–300 s)", "Tiempo límite (1–300 s)")
X(TR_NO_AUTH, "无认证", "無驗證", "None", "なし", "없음", "Aucune", "Keine", "Ninguna")
X(TR_CLEAR_KEY, "清除已保存的密钥", "清除已儲存的金鑰", "Clear saved key", "保存したキーを削除", "저장된 키 지우기", "Effacer la clé", "Gespeicherten Schlüssel löschen", "Borrar clave guardada")
X(TR_KEY_STORED, "已保存加密密钥；留空保留，换机后需重新输入。", "已儲存加密金鑰；留空保留，換機後需重新輸入。", "Encrypted key saved. Leave blank to keep it; enter again after moving to another PC.", "暗号化キーを保存済み。空欄で保持、別PCでは再入力が必要です。", "암호화된 키가 저장되었습니다. 비우면 유지되며 다른 PC에서는 다시 입력하세요.", "Clé chiffrée enregistrée. Laissez vide pour la garder ; ressaisissez-la sur un autre PC.", "Schlüssel verschlüsselt gespeichert. Leer lassen zum Behalten; auf anderem PC neu eingeben.", "Clave cifrada guardada. Déjala vacía para conservarla; reintrodúcela en otro equipo.")
X(TR_OPTIONS_HINT, "高级 JSON：prompt、path；或 body、result、error、headers、languages。变量：${text}、${source}、${target}、${model}。", "進階 JSON：prompt、path；或 body、result、error、headers、languages。變數：${text}、${source}、${target}、${model}。", "Advanced JSON: prompt, path; or body, result, error, headers, languages. Variables: ${text}, ${source}, ${target}, ${model}.", "詳細 JSON: prompt, path / body, result, error, headers, languages。変数: ${text}, ${source}, ${target}, ${model}。", "고급 JSON: prompt, path / body, result, error, headers, languages. 변수: ${text}, ${source}, ${target}, ${model}.", "JSON avancé : prompt, path ; ou body, result, error, headers, languages. Variables : ${text}, ${source}, ${target}, ${model}.", "Erweitertes JSON: prompt, path; oder body, result, error, headers, languages. Variablen: ${text}, ${source}, ${target}, ${model}.", "JSON avanzado: prompt, path; o body, result, error, headers, languages. Variables: ${text}, ${source}, ${target}, ${model}.")
X(TR_TEST_HINT, "测试仅发送 Hello, world!（英语 → 简体中文）。地址须为 HTTPS，本机 HTTP 也可用。保存后再设为默认。", "測試僅傳送 Hello, world!（英語 → 簡體中文）。位址須為 HTTPS，本機 HTTP 亦可。儲存後再設為預設。", "Test sends only Hello, world! (English → Simplified Chinese). Use HTTPS, or local HTTP. Save before setting as default.", "テストは Hello, world! のみ送信（英語→簡体字）。HTTPS またはローカル HTTP を使用。保存後に既定に設定。", "테스트는 Hello, world!만 전송합니다 (영어→중국어 간체). HTTPS 또는 로컬 HTTP를 사용하세요. 저장 후 기본값으로 설정하세요.", "Le test envoie Hello, world! (anglais → chinois simplifié). HTTPS ou HTTP local. Enregistrez avant de définir par défaut.", "Test sendet nur Hello, world! (Englisch → vereinfachtes Chinesisch). HTTPS oder lokales HTTP. Vor Standardauswahl speichern.", "La prueba envía Hello, world! (inglés → chino simplificado). HTTPS o HTTP local. Guarda antes de establecer como predeterminado.")
X(TR_SAVE, "保存服务", "儲存服務", "Save service", "保存", "서비스 저장", "Enregistrer", "Dienst speichern", "Guardar servicio")
X(TR_DEFAULT, "设为默认", "設為預設", "Set default", "既定に設定", "기본값 설정", "Par défaut", "Als Standard", "Predeterminado")
X(TR_CLOSE, "关闭", "關閉", "Close", "閉じる", "닫기", "Fermer", "Schließen", "Cerrar")
X(TR_SETTINGS_HINT, "管理在线服务。托盘可翻译剪贴板或截图，控制页可设置翻译快捷键。截图与图片文件翻译需要 OCR。", "管理線上服務。系統匣可翻譯剪貼簿或截圖，控制頁可設定翻譯快速鍵。截圖與圖片檔案翻譯需要 OCR。", "Manage online services. Translate clipboard text or screen regions from the tray; configure keys in Hotkeys. Image translation requires OCR.", "オンラインサービスを管理します。トレイからクリップボード・範囲を翻訳。キーはホットキー設定で変更。画像翻訳には OCR が必要です。", "온라인 서비스를 관리합니다. 트레이에서 클립보드·화면 영역을 번역하고 단축키에서 키를 설정하세요. 이미지 번역에는 OCR이 필요합니다.", "Gérez les services. Traduisez le presse-papiers ou une zone depuis la barre système ; réglez les touches dans Raccourcis. Les images nécessitent OCR.", "Dienste verwalten. Zwischenablage oder Bildschirmbereich über das Tray übersetzen; Tasten unter Tastenkürzel einstellen. Bilder benötigen OCR.", "Gestiona servicios. Traduce el portapapeles o una región desde la bandeja; configura teclas en Atajos. Las imágenes requieren OCR.")
X(ERR_TIMEOUT,
  "等待用户操作超时\n", "等待使用者操作逾時\n", "Timed out waiting for input\n", "待機がタイムアウトしました\n",
  "사용자 입력 대기 시간이 초과되었습니다\n", "Délai d'attente dépassé\n", "Zeitlimit beim Warten überschritten\n",
  "Tiempo de espera agotado\n")
X(ERR_TIMEOUT_VAL,
  "--timeout 必须是 1 到 3600 之间的整数秒\n", "--timeout 必須是 1 到 3600 之間的整數秒\n",
  "--timeout must be an integer between 1 and 3600 seconds\n", "--timeout は 1〜3600 の整数秒で指定してください\n",
  "--timeout은 1~3600 사이의 정수(초)여야 합니다\n", "--timeout doit être un entier entre 1 et 3600 secondes\n",
  "--timeout muss eine Ganzzahl zwischen 1 und 3600 Sekunden sein\n", "--timeout debe ser un entero entre 1 y 3600 segundos\n")
X(ERR_CLI_CAPTURE_OFF,
  "命令行无交互截屏已在首选项中禁用（可用 --wait 交互框选，或在首选项启用）\n",
  "命令列無互動截圖已在偏好設定中停用（可用 --wait 互動框選，或在偏好設定啟用）\n",
  "Headless CLI capture is disabled in Settings (use --wait for interactive capture, or enable it in Settings)\n",
  "コマンドラインの直接キャプチャは設定で無効です（--wait で手動選択するか、設定で有効にしてください）\n",
  "명령줄 직접 캡처가 설정에서 꺼져 있습니다(--wait를 사용하거나 설정에서 켜세요)\n",
  "La capture CLI directe est désactivée dans les préférences (utilisez --wait ou activez-la)\n",
  "Direkte CLI-Aufnahme ist in den Einstellungen deaktiviert (--wait nutzen oder dort aktivieren)\n",
  "La captura CLI directa está desactivada en los ajustes (usa --wait o actívala en Ajustes)\n")
X(ERR_WINDOW_NOT_FOUND,
  "找不到匹配的窗口：%s\n", "找不到符合的視窗：%s\n", "Window not found: %s\n",
  "一致するウィンドウが見つかりません：%s\n", "일치하는 창을 찾을 수 없습니다: %s\n",
  "Fenêtre introuvable : %s\n", "Fenster nicht gefunden: %s\n", "Ventana no encontrada: %s\n")
X(ERR_WINDOW_MINIMIZED,
  "目标窗口已最小化，无法截取\n", "目標視窗已最小化，無法擷取\n", "Target window is minimized\n",
  "対象ウィンドウが最小化されています\n", "대상 창이 최소화되어 있습니다\n",
  "La fenêtre cible est réduite\n", "Zielfenster ist minimiert\n", "La ventana de destino está minimizada\n")
X(ERR_MONITOR_RANGE,
  "显示器编号超出范围：%s\n", "顯示器編號超出範圍：%s\n", "Monitor index out of range: %s\n",
  "モニター番号が範囲外です：%s\n", "모니터 번호가 범위를 벗어났습니다: %s\n",
  "Index d'écran hors plage : %s\n", "Monitornummer außerhalb des Bereichs: %s\n", "Índice de monitor fuera de rango: %s\n")
X(ERR_MAX_WIDTH,
  "--max-width 必须是 16 到 16384 之间的整数\n", "--max-width 必須是 16 到 16384 之間的整數\n",
  "--max-width must be an integer between 16 and 16384\n", "--max-width は 16〜16384 の整数で指定してください\n",
  "--max-width는 16~16384 사이의 정수여야 합니다\n", "--max-width doit être un entier entre 16 et 16384\n",
  "--max-width muss eine Ganzzahl zwischen 16 und 16384 sein\n", "--max-width debe ser un entero entre 16 y 16384\n")
X(ERR_OPT_CONFLICT,
  "参数组合冲突或无效\n", "參數組合衝突或無效\n", "Conflicting or invalid option combination\n",
  "オプションの組み合わせが無効です\n", "옵션 조합이 충돌하거나 잘못되었습니다\n",
  "Combinaison d'options invalide ou en conflit\n", "Widersprüchliche oder ungültige Optionen\n",
  "Combinación de opciones inválida o en conflicto\n")
X(ERR_OCR_MISSING,
  "未安装文字识别模块（请在首选项安装 OCR 模块）\n", "未安裝文字辨識模組（請在偏好設定安裝 OCR 模組）\n",
  "Text recognition module is not installed (install OCR in Settings)\n",
  "文字認識モジュールが未インストールです（設定から導入してください）\n",
  "텍스트 인식 모듈이 설치되지 않았습니다 (설정에서 설치하세요)\n",
  "Module OCR non installé (installez-le dans les préférences)\n",
  "Texterkennungsmodul nicht installiert (in den Einstellungen installieren)\n",
  "Módulo OCR no instalado (instálalo en Ajustes)\n")
X(ERR_PIN_POS,
  "--pos 的格式是 X,Y，例如 --pos 100,100\n", "--pos 的格式是 X,Y，例如 --pos 100,100\n",
  "--pos takes X,Y, e.g. --pos 100,100\n", "--pos の形式は X,Y です（例：--pos 100,100）\n",
  "--pos 형식은 X,Y입니다 (예: --pos 100,100)\n", "--pos attend X,Y, ex. --pos 100,100\n",
  "--pos erwartet X,Y, z. B. --pos 100,100\n", "--pos usa X,Y, p. ej. --pos 100,100\n")
X(ERR_PIN_NOT_FOUND,
  "找不到编号为 %s 的贴图\n", "找不到編號為 %s 的貼圖\n", "Pin not found: %s\n",
  "番号 %s のピンが見つかりません\n", "ID %s 고정 이미지를 찾을 수 없습니다\n",
  "Épingle introuvable : %s\n", "Pin nicht gefunden: %s\n", "Imagen fijada no encontrada: %s\n")
X(PIN_CLOSED_ONE,
  "已关闭贴图 #%d\n", "已關閉貼圖 #%d\n", "Closed pin #%d\n", "ピン #%d を閉じました\n",
  "고정 이미지 #%d 닫힘\n", "Épingle #%d fermée\n", "Pin #%d geschlossen\n", "Fijada #%d cerrada\n")
X(PIN_CLOSED_ALL,
  "已关闭 %d 个贴图\n", "已關閉 %d 個貼圖\n", "Closed %d pin(s)\n", "%d 個のピンを閉じました\n",
  "고정 이미지 %d개 닫힘\n", "%d épingle(s) fermée(s)\n", "%d Pin(s) geschlossen\n", "%d imagen(es) cerrada(s)\n")
X(CLIP_EMPTY_TEXT,
  "剪贴板里没有文字\n", "剪貼簿裡沒有文字\n", "No text in the clipboard\n",
  "クリップボードにテキストがありません\n", "클립보드에 텍스트가 없습니다\n",
  "Aucun texte dans le presse-papiers\n", "Kein Text in der Zwischenablage\n",
  "No hay texto en el portapapeles\n")
X(CLIP_TYPE_FMT,
  "剪贴板内容：%s\n", "剪貼簿內容：%s\n", "Clipboard: %s\n", "クリップボード：%s\n",
  "클립보드: %s\n", "Presse-papiers : %s\n", "Zwischenablage: %s\n", "Portapapeles: %s\n")
X(PICK_DONE,
  "已取色：%s（%d, %d）\n", "已取色：%s（%d, %d）\n", "Picked %s (%d, %d)\n",
  "色を取得：%s（%d, %d）\n", "색상 추출: %s (%d, %d)\n", "Couleur : %s (%d, %d)\n",
  "Farbe: %s (%d, %d)\n", "Color: %s (%d, %d)\n")
X(PICK_CANCELLED,
  "取色已取消\n", "取色已取消\n", "Color picker cancelled\n", "カラーピッカーをキャンセルしました\n",
  "색상 추출이 취소되었습니다\n", "Pipette annulée\n", "Farbwähler abgebrochen\n",
  "Cuentagotas cancelado\n")
X(ERR_MISSING_VALUE,
  "%s 后面缺少参数值\n", "%s 後面缺少參數值\n", "%s needs a value\n", "%s に値がありません\n",
  "%s 뒤에 값이 없습니다\n", "%s : valeur manquante\n", "%s braucht einen Wert\n", "%s necesita un valor\n")
X(ERR_UNKNOWN_ARG,
  "不认识的参数：%s（用 CapGo help 查看用法）\n", "未知的參數：%s（用 CapGo help 查看用法）\n",
  "Unknown option: %s (see CapGo help)\n", "不明なオプション：%s（使い方は CapGo help）\n",
  "알 수 없는 옵션: %s (CapGo help 참고)\n", "Option inconnue : %s (voir CapGo help)\n",
  "Unbekannte Option: %s (siehe CapGo help)\n", "Opción desconocida: %s (ver CapGo help)\n")
X(PRIVACY_DONE,
  "已打码 %d 处：%s\n", "已打碼 %d 處：%s\n", "Masked %d region(s): %s\n",
  "%d 箇所をマスクしました：%s\n", "%d개 영역 가림: %s\n", "%d zone(s) masquée(s) : %s\n",
  "%d Bereich(e) unkenntlich gemacht: %s\n", "%d zona(s) ocultada(s): %s\n")
X(REC_DONE,
  "已保存录屏：%s\n", "已儲存錄影：%s\n", "Recording saved: %s\n",
  "録画を保存しました：%s\n", "녹화 저장됨: %s\n", "Enregistrement enregistré : %s\n",
  "Aufnahme gespeichert: %s\n", "Grabación guardada: %s\n")
X(REC_STARTED,
  "已开始录屏：%s\n", "已開始錄影：%s\n", "Recording started: %s\n",
  "録画を開始しました：%s\n", "녹화 시작됨: %s\n", "Enregistrement démarré : %s\n",
  "Aufnahme gestartet: %s\n", "Grabación iniciada: %s\n")
X(ANNOTATE_DONE,
  "已应用 %d 项标注：%s\n", "已套用 %d 項標註：%s\n", "Applied %d annotation(s): %s\n",
  "%d 件の注釈を適用しました：%s\n", "주석 %d개 적용됨: %s\n", "%d annotation(s) appliquée(s) : %s\n",
  "%d Anmerkung(en) angewendet: %s\n", "%d anotación(es) aplicada(s): %s\n")
X(SCROLL_DONE,
  "已拼接 %d×%d（%d 步）：%s\n", "已拼接 %d×%d（%d 步）：%s\n", "Stitched %d×%d (%d steps): %s\n",
  "%d×%d を結合しました（%d ステップ）：%s\n", "%d×%d 병합됨 (%d단계): %s\n",
  "Assemblé %d×%d (%d étapes) : %s\n", "%d×%d zusammengefügt (%d Schritte): %s\n",
  "Unido %d×%d (%d pasos): %s\n")
X(ERR_DURATION,
  "--duration 必须是 1 到 300 之间的整数秒\n", "--duration 必須是 1 到 300 之間的整數秒\n",
  "--duration must be an integer between 1 and 300 seconds\n", "--duration は 1〜300 の整数秒で指定してください\n",
  "--duration은 1~300 사이의 정수(초)여야 합니다\n", "--duration doit être un entier entre 1 et 300 secondes\n",
  "--duration muss eine Ganzzahl zwischen 1 und 300 Sekunden sein\n", "--duration debe ser un entero entre 1 y 300 segundos\n")
X(ERR_FPS,
  "--fps 必须是 5 到 60 之间的整数\n", "--fps 必須是 5 到 60 之間的整數\n",
  "--fps must be an integer between 5 and 60\n", "--fps は 5〜60 の整数で指定してください\n",
  "--fps는 5~60 사이의 정수여야 합니다\n", "--fps doit être un entier entre 5 et 60\n",
  "--fps muss eine Ganzzahl zwischen 5 und 60 sein\n", "--fps debe ser un entero entre 5 y 60\n")
X(ERR_AUDIO,
  "--audio 只支持 off、sys、mic 或 both\n", "--audio 僅支援 off、sys、mic 或 both\n",
  "--audio must be off, sys, mic, or both\n", "--audio は off / sys / mic / both のいずれかを指定してください\n",
  "--audio는 off, sys, mic 또는 both여야 합니다\n", "--audio doit valoir off, sys, mic ou both\n",
  "--audio muss off, sys, mic oder both sein\n", "--audio debe ser off, sys, mic o both\n")
X(ERR_REC_BUSY,
  "已有命令行录屏正在进行，请先 --stop\n", "已有命令列錄影正在進行，請先 --stop\n",
  "A CLI recording is already running; stop it first with --stop\n",
  "CLI 録画がすでに実行中です。先に --stop で終了してください\n",
  "CLI 녹화가 이미 실행 중입니다. 먼저 --stop으로 중지하세요\n",
  "Un enregistrement CLI est déjà en cours ; arrêtez-le avec --stop\n",
  "Eine CLI-Aufnahme läuft bereits; erst mit --stop beenden\n",
  "Ya hay una grabación CLI en curso; deténla primero con --stop\n")
X(ERR_REC_NONE,
  "当前没有正在进行的命令行录屏\n", "目前沒有正在進行的命令列錄影\n",
  "No active CLI recording\n", "実行中の CLI 録画はありません\n",
  "실행 중인 CLI 녹화가 없습니다\n", "Aucun enregistrement CLI en cours\n",
  "Keine aktive CLI-Aufnahme\n", "No hay ninguna grabación CLI activa\n")
X(ERR_BAD_SPEC,
  "标注规格无效或无法读取 JSON\n", "標註規格無效或無法讀取 JSON\n",
  "Invalid annotation spec JSON\n", "注釈 JSON の形式が不正か読み込めません\n",
  "잘못된 주석 JSON 사양입니다\n", "Spécification JSON d'annotation invalide\n",
  "Ungültige JSON-Spezifikation für Anmerkungen\n", "Especificación JSON de anotación no válida\n")
X(ERR_SCROLL_SMALL,
  "滚动截图区域宽高至少需要 32×32 像素\n", "捲動截圖區域寬高至少需要 32×32 像素\n",
  "Scroll region must be at least 32×32 pixels\n", "スクロール範囲は 32×32 ピクセル以上必要です\n",
  "스크롤 영역은 최소 32×32 픽셀이어야 합니다\n", "La zone de défilement doit faire au moins 32×32 pixels\n",
  "Der Scrollbereich muss mindestens 32×32 Pixel groß sein\n", "La región de desplazamiento debe medir al menos 32×32 píxeles\n")
X(ERR_SCROLL_POINT,
  "滚动点必须位于截图区域内，且坐标在 -32768 到 32767 之间\n", "捲動點必須位於截圖區域內，且座標在 -32768 到 32767 之間\n",
  "Scroll point must be inside the capture region, with coordinates from -32768 to 32767\n",
  "スクロール位置は撮影範囲内で、座標は -32768〜32767 にしてください\n",
  "스크롤 지점은 캡처 영역 안에 있어야 하며 좌표는 -32768~32767이어야 합니다\n",
  "Le point de défilement doit être dans la zone capturée, avec des coordonnées de -32768 à 32767\n",
  "Der Scrollpunkt muss im Aufnahmebereich liegen, mit Koordinaten von -32768 bis 32767\n",
  "El punto de desplazamiento debe estar en la región de captura, con coordenadas de -32768 a 32767\n")
X(ERR_SCROLL_TARGET,
  "滚动目标已变化、移动或滚动点被遮挡，请保持目标可见后重试\n", "捲動目標已變更、移動或捲動點被遮擋，請保持目標可見後重試\n",
  "Scroll target changed, moved, or the scroll point is covered; keep the target visible and retry\n",
  "対象が変更・移動したか、スクロール位置が隠れています。対象を表示して再試行してください\n",
  "스크롤 대상이 변경 또는 이동했거나 스크롤 지점이 가려졌습니다. 대상을 표시한 후 다시 시도하세요\n",
  "La cible a changé, bougé ou le point de défilement est masqué ; gardez la cible visible et réessayez\n",
  "Scrollziel geändert, verschoben oder Scrollpunkt verdeckt; Ziel sichtbar halten und erneut versuchen\n",
  "El destino cambió, se movió o el punto está cubierto; mantén el destino visible y reintenta\n")
X(ERR_SCROLL_INPUT,
  "无法向目标发送滚轮消息，已停止；不会改用全局鼠标输入\n", "無法向目標傳送滾輪訊息，已停止；不會改用全域滑鼠輸入\n",
  "Could not send a wheel message to the target; stopped without global mouse input\n",
  "対象にホイールメッセージを送信できません。グローバル入力に切り替えず停止しました\n",
  "대상에 휠 메시지를 보낼 수 없어 중지했습니다. 전역 마우스 입력으로 전환하지 않습니다\n",
  "Impossible d'envoyer le message à la cible ; arrêt sans entrée souris globale\n",
  "Mausradnachricht an das Ziel fehlgeschlagen; ohne globale Mauseingabe gestoppt\n",
  "No se pudo enviar el mensaje al destino; detenido sin entrada global del ratón\n")
X(ERR_SCROLL_LOST,
  "滚动截图拼接丢失，已停止且未保存不完整长图\n", "捲動截圖拼接遺失，已停止且未儲存不完整長圖\n",
  "Scroll stitching lost alignment; stopped without saving an incomplete image\n",
  "スクロール画像の結合に失敗しました。不完全な画像は保存せず停止しました\n",
  "스크롤 이미지 정렬에 실패하여 중지했습니다. 불완전한 이미지는 저장하지 않았습니다\n",
  "Alignement du défilement perdu ; arrêt sans sauvegarder d'image incomplète\n",
  "Ausrichtung beim Zusammenfügen verloren; ohne unvollständiges Bild gestoppt\n",
  "Se perdió la alineación; detenido sin guardar una imagen incompleta\n")
X(ERR_SCROLL_PROGRESS,
  "未拼接出超出首屏的内容，目标可能不支持滚轮消息、已在边界或因完全遮挡暂停重绘；未保存长图\n",
  "未拼接出超出首屏的內容，目標可能不支援滾輪訊息、已在邊界或因完全遮擋暫停重繪；未儲存長圖\n",
  "No content beyond the first viewport; target may not support wheel messages, is at a boundary, or paused redrawing while fully covered; no image saved\n",
  "最初の画面を超える内容がありません。対象が未対応、端に達している、または完全に隠れて再描画が停止している可能性があります。画像は保存しませんでした\n",
  "첫 화면을 넘는 내용이 없습니다. 대상이 휠 메시지를 지원하지 않거나 경계에 있거나 완전히 가려져 다시 그리기를 일시 중지했을 수 있습니다. 저장하지 않았습니다\n",
  "Aucun contenu au-delà du premier écran ; cible incompatible, déjà à la limite ou redessin suspendu lorsqu'elle est entièrement masquée ; aucune image sauvegardée\n",
  "Kein Inhalt über das erste Sichtfeld hinaus; Ziel unterstützt Mausradnachrichten nicht, ist am Rand oder pausiert das Neuzeichnen bei vollständiger Verdeckung; kein Bild gespeichert\n",
  "Sin contenido más allá de la primera vista; destino incompatible, en el límite o con el redibujado pausado al estar totalmente cubierto; no se guardó imagen\n")
X(ERR_BAD_RECT,
  "--rect 的格式是 X,Y,宽,高，例如 --rect 0,0,800,600\n", "--rect 的格式是 X,Y,寬,高，例如 --rect 0,0,800,600\n",
  "--rect takes X,Y,width,height, e.g. --rect 0,0,800,600\n",
  "--rect の形式は X,Y,幅,高さ です（例：--rect 0,0,800,600）\n",
  "--rect 형식은 X,Y,너비,높이입니다 (예: --rect 0,0,800,600)\n",
  "--rect attend X,Y,largeur,hauteur, ex. --rect 0,0,800,600\n",
  "--rect erwartet X,Y,Breite,Höhe, z. B. --rect 0,0,800,600\n",
  "--rect usa X,Y,ancho,alto, p. ej. --rect 0,0,800,600\n")
X(ERR_BAD_POINT,
  "--scroll-at 的格式是 X,Y，例如 --scroll-at 500,400\n", "--scroll-at 的格式是 X,Y，例如 --scroll-at 500,400\n",
  "--scroll-at takes X,Y, e.g. --scroll-at 500,400\n",
  "--scroll-at の形式は X,Y です（例：--scroll-at 500,400）\n",
  "--scroll-at 형식은 X,Y입니다 (예: --scroll-at 500,400)\n",
  "--scroll-at attend X,Y, ex. --scroll-at 500,400\n",
  "--scroll-at erwartet X,Y, z. B. --scroll-at 500,400\n",
  "--scroll-at usa X,Y, p. ej. --scroll-at 500,400\n")
X(ERR_SCROLL_STEPS,
  "--steps 必须是 1 到 500 之间的整数\n", "--steps 必須是 1 到 500 之間的整數\n",
  "--steps must be an integer between 1 and 500\n", "--steps は 1〜500 の整数で指定してください\n",
  "--steps는 1~500 사이의 정수여야 합니다\n", "--steps doit être un entier entre 1 et 500\n",
  "--steps muss eine Ganzzahl zwischen 1 und 500 sein\n", "--steps debe ser un entero entre 1 y 500\n")
X(ERR_SCROLL_DELAY,
  "--delay 必须是 50 到 5000 之间的整数毫秒\n", "--delay 必須是 50 到 5000 之間的整數毫秒\n",
  "--delay must be an integer between 50 and 5000 ms\n", "--delay は 50〜5000 の整数ミリ秒で指定してください\n",
  "--delay는 50~5000 사이의 정수(ms)여야 합니다\n", "--delay doit être un entier entre 50 et 5000 ms\n",
  "--delay muss eine Ganzzahl zwischen 50 und 5000 ms sein\n", "--delay debe ser un entero entre 50 y 5000 ms\n")
X(ERR_SCROLL_WHEEL,
  "--wheel 必须是 -50 到 50 之间的非零整数\n", "--wheel 必須是 -50 到 50 之間的非零整數\n",
  "--wheel must be a non-zero integer between -50 and 50\n", "--wheel は -50〜50 の 0 以外の整数で指定してください\n",
  "--wheel은 -50~50 사이의 0이 아닌 정수여야 합니다\n", "--wheel doit être un entier non nul entre -50 et 50\n",
  "--wheel muss eine Ganzzahl ungleich 0 zwischen -50 und 50 sein\n", "--wheel debe ser un entero distinto de cero entre -50 y 50\n")
X(ERR_MAX_HEIGHT,
  "--max-height 必须是 64 到 32000 之间的整数\n", "--max-height 必須是 64 到 32000 之間的整數\n",
  "--max-height must be an integer between 64 and 32000\n", "--max-height は 64〜32000 の整数で指定してください\n",
  "--max-height는 64~32000 사이의 정수여야 합니다\n", "--max-height doit être un entier entre 64 et 32000\n",
  "--max-height muss eine Ganzzahl zwischen 64 und 32000 sein\n", "--max-height debe ser un entero entre 64 y 32000\n")
#endif
