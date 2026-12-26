音色包格式 v1
将 .bjvoice.zip 作为整体导入支持该格式的工具。解包后 audio/ 中的 FLAC 可无损转回单声道 PCM16 WAV。
编辑源目录时保留相对路径和采样率。manifest.json 的 metadata 按无扩展名相对路径索引，is_short 为短片段路径列表。
在仓库根目录运行 python remake/voicepack.py 重新打包。源录音的使用、修改和分发须遵守原授权，详见项目许可与来源说明。
