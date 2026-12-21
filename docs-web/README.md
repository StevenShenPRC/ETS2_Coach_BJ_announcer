# ETS2-BJ 下载站

主站 https://www.stevenshen.cn/ETS2-BJ/ 和东京站 https://tokyo.stevenshen.top/ETS2-BJ/ 使用同一份静态页面。两个域名若指向不同服务器，分别部署。站点根目录为 /var/www/html，确保 Web 服务器在 /ETS2-BJ/ 使用 index.html，允许读取 JSON 与 EXE。建议 metadata.json 禁用缓存。

在 Debian 上确保已安装 cron、bash、curl、python3、util-linux 和 coreutils。将仓库中的 `docs-web/sync.sh` 上传至 `/usr/local/bin/sync.sh`，由 root 管理。如果脚本经过 Windows 复制，可以先用 `sudo sed -i 's/\r$//' /usr/local/bin/sync.sh` 确保使用 Unix（LF）换行符。执行 `sudo crontab -e`，添加一行。

```cron
17 3 * * * /bin/bash /usr/local/bin/sync.sh >>/var/log/ets2-bj-sync.log 2>&1
```

如果之前已配置 `/etc/cron.d/ets2-bj`，请停用旧任务，避免重复运行。可用 `sudo /bin/bash /usr/local/bin/sync.sh` 手动试跑。

每天按服务器当地时间 03:17 从 GitHub 的 remake 分支同步网页和清单。页面内嵌样式、脚本和插图。清单在第一个正式版发布后生成，之前仅更新网页并报告清单未就绪。需要服务器能够匿名访问 GitHub 仓库和发布附件。

本地已有同一份文件且大小和 SHA-256 均一致时不重复下载。脚本先校验新文件，再依次替换安装包和 metadata.json。最后仅清理符合正式版命名的旧包。校验失败时保留原清单和原安装包。脚本自身不自动替换。可通过 ETS2_DEST 指定其他绝对路径用于测试。

发布前可在 Linux 仓库根目录执行 `bash remake/tests/mirror.sh`，使用模拟下载测试部署和损坏文件回退，另需 jq。

GitHub 正式版附件为 BeijingBus-Setup-vX.Y.Z.exe，脚本下载并校验后在服务器保存为 BeijingBus-Setup-latest-vX.Y.Z.exe。metadata.json 原样同步，其中 filename 与 url 指向 GitHub 原始附件，mirrors 指向自建站的 latest 文件。
