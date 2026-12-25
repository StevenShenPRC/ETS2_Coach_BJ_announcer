# 北京公交荣誉线路风挡装饰件（通用资源包）

本版本使用 **用户修改后的两份 PSD**，未使用上一批尚待核对的青年文明号和敬老爱老线路草稿。

## 资源

| ID | 名称 | 原图 | 游戏纹理 | 模型宽 × 高 × 厚 |
|---|---|---|---|---|
| worker_pioneer | 工人先锋号线路 | 2500×500 | 2048×512 | 650×130×1 mm |
| quality_service | 优质服务车 | 2200×500 | 2048×512 | 650×147.727×1 mm |

尺寸是为通用附件选择的参考值，并非实物测量值。后续可按客车实物和窗户大小等比例缩放。

- `source/`：修改后的 PSD 原件及其 PNG 合成图。
- `models/`：每款独立的 Blender (.blend) 模型与 GLB 模型；纹理已经嵌入。
- `dds/`：BC1/DXT1 贴图，完整 mipmap（2048×512 主贴图均为 12 级）；无需等黑夜发光，按纸质漫反射处理。
- `scs_source/vehicle/truck/upgrade/bj_honor_sticker/`：手工生成的 SCS 中间格式 PIM、PIT、TGA、文本 TOBJ，供 Conversion Tools 编译。
- `build_assets.py`、`build_blender.py`：可重复生成纹理与几何。
- `add_vehicle.py`、`build_scs.ps1`：生成车型适配定义、调用正式转换器并打包。

## 模型挂载

Blender 坐标系：X 为左右，Z 向上，正面法线为 -Y，原点为贴纸几何中心。SCS 中间模型转换为 X 横向、Y 向上、正面 +Z。请根据实际车辆 locator 的旋转调整方向（如果反向则旋转 180 度）。

每款为独立薄片，正面纹理、背面米白色纸背、边缘一致，合计 12 个三角面，无碰撞体、骨骼或动画。避免将模型直接与玻璃面重合，必要时留约 1–3 mm 间距防止 Z-fighting。不同视角玻璃模型若使用不同坐标，需要分别适配 interior_model/exterior_model。

## 重新生成

在本目录执行：

```powershell
python -m pip install Pillow
python build_assets.py
& 'C:\Program Files\Blender Foundation\Blender 5.3\blender.exe' --background --factory-startup --python build_blender.py
```

PSD 合成图保留 RGBA；游戏文件按不透明贴纸处理，保留 RGB 原始色彩，少量边缘像素的半透明 alpha 不进入 DDS。2048×512 纹理不必和原图保持同样像素宽高比——面片尺寸使用原始图像比例，UV 恢复正确外观。

## 编译与车型适配

1. 从 [SCS 官方 Conversion Tools](https://modding.scssoft.com/wiki/Documentation/Tools/Conversion_Tools) 下载适合游戏版本的转换工具并解压。目前官方 v2.21 适用于 ETS2/ATS 1.58+。
2. 资源包不带任何既有游戏车辆的模型、定义或 locator。先确认目标车型内部目录名以及已有附件类型/挂点。
3. 若有该车型可用的挂点，生成适配定义（示例名仅作占位，必须替换）：

```powershell
python add_vehicle.py --vehicle maker.model --slot win_dec --out adapter
.\build_scs.ps1 -ConversionTools 'D:\SCS\conversion_tools' -Adapter '.\adapter'
```

也可不传 `-Adapter`，仅生成资源型 .scs；此时没有可供玩家选装的车型定义。转换脚本在隔离的临时目录复制官方工具，不覆盖用户已有的 base 和 cache。如果挂载点不存在，须先给目标车型模型增加挂点，不能仅靠通用定义显示。

## 验证及局限

Blender 5.3 已成功生成并导出两个模型，并检查全部三角面非零面积、物理尺寸、UV 和贴图。DDS 使用 BC1 DXT1 格式及完整 mipmap，已通过解码检查。

**尚未完成官方 SCS 二进制转换或游戏内测试**：本机未检出安装的 Conversion Tools，直接访问官方工具下载地址及 GitHub 网络失败。PIM/PIT 属于依照公开格式实现的中间文件，尚待官方转换器验证。不可将本目录直接重命名 .scs 作为成品加载。

参考：[SCS 中间文件格式](https://modding.scssoft.com/wiki/Documentation/Engine/Formats)、[SCS accessory_addon_data](https://modding.scssoft.com/wiki/Documentation/Engine/Units/accessory_addon_data)。
