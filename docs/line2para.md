# 原图翻译的段落模型

CapGo 在 PP-OCR 辅助进程内用已有的 ONNX Runtime 运行 line2para，为水平文字分段。竖排和斜排保留各自的文字框，系统 OCR 直接使用识别行。模型接收原图像素和 OCR 行矩形，给出同段成员；每段按原 OCR 顺序取行，段落按首行顺序提交翻译。英文段内软换行以空格连接，连续中日文字直接连接，显式项目符号前保留换行。分组失败会在译图卡片显示错误，重新选择翻译服务或重试时可重新分组。

带 OCR 的便携版在原 OCR ZIP 前携带模型。其他版本在首次需要分组的在线译图时下载并缓存模型到程序旁的 `ocr/`。离线翻译只使用已有权重。如需在断网前预置，可将下列文件原样放入 `ocr/`。普通截图、文字识别和纯文本翻译均可单独使用。

- 文件名为 `line2para_1_2-epoch12-signed-1.625.onnx`，大小为 3,061,303 字节。[固定版本下载](https://www.modelscope.cn/models/mgchao/SnowShotOCR/resolve/a74b1a19f017058b3481906cbdb345622f2f2911/line2para/line2para_1_2-epoch12-signed-1.625.onnx)
- SHA-256 为 `956253efb9eefe81692b5ba88b2923f1a012427933768acd5657c509b7363ac5`。本地文件、下载和便携包内的权重均在创建会话前校验。
- 从仓库根目录执行 `tools/check_line2para.ps1` 可用 `build/ocr/` 中的本地模型核对双栏交错行的段落成员和取消行为。检查仅绘制固定样图。
- C 实现适配了上游的行对候选、颜色与笔画特征、邻域特征以及 signed 解码。上游以四边形表示行；CapGo 直接在已有的水平或竖直矩形上计算特征。模型以及所适配的代码使用 Apache-2.0 许可证。[上游实现](https://github.com/mg-chao/simd-paddle-ocr-rs/tree/3a9d9215c132d5a9f9a0232e7f8fec659e7dd5a3/src/paragraph) · [模型说明](https://www.modelscope.cn/models/mgchao/SnowShotOCR/resolve/2a8362d93908d34088fd15d0e670a2e03405dd89/line2para/README.md) · [随附许可与归属](../res/line2para-license.txt)
