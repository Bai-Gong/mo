# 百工·墨原生预览

需要 Qt 6.10 Quick、QuickControls2、Concurrent、Test 和 Fang 0.1.0。把两者的安装前缀加入 CMAKE_PREFIX_PATH。

```sh
cmake -S native -B build-native -DCMAKE_BUILD_TYPE=Release
cmake --build build-native
ctest --test-dir build-native --output-on-failure
cmake --install build-native --prefix "$HOME/BaiGongPreview"
```

## 操作

应用展示旧版 M4 验收图的九层可编辑示例。用文件菜单新建白色、透明或前景色图像，也可拖入多个 PNG 或 JPEG。标签独立保留平移、倍率、选区与历史。

- 画布有焦点时按 H、I、M、O、L、B、E、C、T 切换抓手、吸管、矩形、椭圆、套索、画笔、橡皮、裁剪和文字。空格或中键拖动平移，滚轮围绕光标缩放。画布下方可输入 1% 至 3200%。
- 在右侧新建像素、文字或调整层，点击圆点切换可见性。亮度、曲线、色相仅作用于下方图层。曲线可添加、拖动和右键移除控制点。文字图层可重设位置、内容和字体。只有像素层可绘制和填充。
- 另存输出合成图像，PNG 保留透明度，JPEG 丢弃透明通道。两种格式都不保存分层状态。检查另存结果后再关窗口。RGB 色彩配置随图片写出，非 RGB 配置转换为 sRGB 后编辑。

## 兼容与限制

原生版由 C++ 处理 RGBA8 非预乘像素、选区和历史，使用 Qt 解码、字体整形和原子文件写入。与旧版的字体、抗锯齿和 JPEG 压缩结果可能略有不同。单边最多 16384 像素，总面积不超过 67108864 像素，最多 512 层，单文档当前图层像素上限 1 GiB。历史最多 50 步，按 512 MiB 预算回收较早状态。至少保留最近一次操作。

tests/v1.rgba 来自旧版 6cfa4fc 的 Rust 内核，按 tests/ink.cpp 中 reference 的顺序保存 10 帧 12×9 RGBA8。测试逐字节核对矩形填充、椭圆和四种混合模式、套索画笔、擦除、亮度、曲线与色相。另测分层示例、裁剪文字位置、连续历史跳转、坏文件隔离、鼠标缩放定位、图层面板与 Display P3 图片往返。测试只使用本机文件和临时目录。
