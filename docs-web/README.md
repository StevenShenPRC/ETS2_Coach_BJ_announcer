# ETS2-BJ 下载站

主站 https://www.stevenshen.cn/ETS2-BJ/ 和东京站 https://tokyo.stevenshen.top/ETS2-BJ/ 使用同一份静态页面。两个域名若指向不同服务器，分别部署。站点根目录为 /var/www/html，确保 Web 服务器在 /ETS2-BJ/ 使用 index.html，允许读取 JSON 与 EXE。建议 metadata.json 和 prerelease.json 禁用缓存。

在 Debian 上确保已安装 cron、bash、curl、python3、util-linux 和 coreutils。将仓库中的 `docs-web/sync.sh` 上传至 `/usr/local/bin/sync.sh`，由 root 管理。如果脚本经过 Windows 复制，可以先用 `sudo sed -i 's/\r$//' /usr/local/bin/sync.sh` 确保使用 Unix（LF）换行符。执行 `sudo crontab -e`，添加一行。

```cron
17 3 * * * /bin/bash /usr/local/bin/sync.sh >>/var/log/ets2-bj-sync.log 2>&1
```

如果之前已配置 `/etc/cron.d/ets2-bj`，请停用旧任务，避免重复运行。可用 `sudo /bin/bash /usr/local/bin/sync.sh` 手动试跑。

每天按服务器当地时间 03:17 从 GitHub 的 remake 分支同步网页和清单。页面内嵌样式、脚本和插图。清单在第一个正式版发布后生成，之前仅更新网页并报告清单未就绪。需要服务器能够匿名访问 GitHub 仓库和发布附件。

本地已有同一份文件且大小和 SHA-256 均一致时不重复下载。脚本先校验新文件，再依次替换安装包和 metadata.json。两个渠道分别清理各自的旧包。校验失败时保留原清单和原安装包。脚本自身不自动替换。可通过 ETS2_DEST 指定其他绝对路径用于测试。

发布前可在 Linux 仓库根目录执行 `bash remake/tests/mirror.sh`，使用模拟下载测试部署和损坏文件回退，不需要联网。
GitHub 正式版附件为 BeijingBus-Setup-vX.Y.Z.exe，脚本下载并校验后在服务器保存为 BeijingBus-Setup-latest-vX.Y.Z.exe。metadata.json 原样同步，其中 filename 与 url 指向 GitHub 原始附件，mirrors 指向自建站的 latest 文件。

## 预发布版

更新两站的 /usr/local/bin/sync.sh 后各手动执行一次。需允许访问 api.github.com。正式版同步成功后，脚本分页查询 GitHub Releases，选择版本高于正式版的最高预发布安装包，支持 alpha、beta、rc 和 beta1、beta.1 等编号。使用附件的 SHA-256 digest 和大小校验，成功后发布 BeijingBus-Setup-preview-vX.Y.Z-beta1.exe 和 prerelease.json。缺少摘要、请求失败或校验失败会保留已有预发布文件并报错。成功查询且无符合条件的版本时清理预发布文件。

网页默认勾选尝鲜，无可用新测试版时回退到正式版。取消勾选仅显示正式版。桌面端继续使用 metadata.json。

## 每日访问与下载统计

两站各自生成 site-stats.json。GitHub Actions 北京时间 01:37 拉取快照和 GitHub Releases 附件计数，更新 remake 分支 docs-web/metadata.json 的 stats 字段。服务器仍由 sync.sh 每天 03:17 同步整份清单，即使安装包未变也会更新统计。页面选择预发布版时仍从正式版清单读取统计。未生成 stats 时隐藏统计区域。

### 服务器部署（Debian，两站各一次）

以下时间按 Asia/Shanghai 配置。若 cron 使用其他时区，请换算服务器本地时间。以 root 在仓库根目录执行，确保已安装 nginx、logrotate、cron、python3 和 util-linux。

~~~sh
install -d -m 0750 -g www-data /var/log/ets2-bj
install -d -m 0750 /var/lib/ets2-bj
install -d -m 0755 /var/www/html/ETS2-BJ
install -m 0644 docs-web/ets2-bj.conf /etc/nginx/conf.d/ets2-bj.conf
install -m 0644 docs-web/ets2-bj.logrotate /etc/logrotate.d/ets2-bj
install -m 0755 docs-web/stats.py /usr/local/bin/ets2-stats.py
install -m 0755 docs-web/sync.sh /usr/local/bin/sync.sh
~~~

确保 conf.d 在 http 块中加载。把下面一行加到对应站点已有的 server 块。若 location 自己设置了 access_log，请在相应 location 追加。Nginx 的 access_log 会覆盖上层继承，若需保留原通用访问日志，请在同一层显式保留原指令。两个域名共用一台服务器时，分别使用独立日志、状态和站点目录，避免同一份快照被加两次。

~~~nginx
access_log /var/log/ets2-bj/access.log ets2_counts if=$ets2_record;
~~~

执行 `nginx -t && systemctl reload nginx`，访问落地页并检查专用日志。用 `logrotate -d /etc/logrotate.conf` 检查配置，确保系统每日运行 logrotate。日志目录独立于 /var/log/nginx，避免系统默认规则重复轮替。专用日志只记时间、方法、路径、状态及字节数，无 IP、查询参数和 User-Agent。

在 root crontab 中增加下面一行，保留前面的 03:17 同步任务。独立执行使下载或 GitHub 网络故障不会中断本地统计。

~~~cron
23 0 * * * umask 022 && /usr/bin/flock -n /var/lib/ets2-bj/collect.lock /usr/bin/python3 /usr/local/bin/ets2-stats.py collect /var/log/ets2-bj/access.log /var/lib/ets2-bj/daily.json /var/www/html/ETS2-BJ/site-stats.json
~~~

按日志时间转换为北京时间，统计到前一天。首次运行从最近七天内首条记录开始，当天才启用时次日生成快照。轮替保留 14 份，延迟压缩，通知 Nginx 重新打开文件。采集器读取当前文件、数字后缀和 .gz 文件，按日期覆盖最近七天。扫描期间若发生轮替或历史计数减少则中止，待轮替完成后重跑。备份 daily.json，丢失该文件会导致早期累计值丢失。长时间停机后需恢复缺失日志。

### GitHub 部署

将 .github/workflows/download-stats.yml 同步到仓库默认分支（本地 origin/HEAD 指向 main），定时触发依赖默认分支。脚本、网页、发布工作流和清单放在 remake。确保 Actions 的 GITHUB_TOKEN 可写入 remake，且两个站点的 /ETS2-BJ/site-stats.json 可公开读取并禁用缓存。可手动运行 Beijing Bus download statistics 验证。服务器无需写入 GitHub 的令牌。任务延迟超过同步时间时，可补跑 sync.sh。

stats.cn 和 stats.jp 各自保存 start、through、views、stable、preview、ranges。快照缺失、过期或计数回退时沿用该站上次数据，各站起止日期与更新状态仅在 Actions 日志和运行摘要中显示。stats.github 为公开 Releases 现存安装包的 download_count 之和，stats.asOf 为采集日期。逐日记录不进入清单，桌面端读取上限为 16,384 字符。

- 浏览量计落地页和 index.html 的 GET 200、304，不计更新检查。
- 镜像下载计 GET 200 且已发送字节数等于响应 Content-Length 的安装包。206 单列为 ranges，不折算下载次数。含自动更新，不代表独立用户或安装成功。
- GitHub 下载数含镜像同步，单独显示。仅显示有记录的站点，未采集不填零。

本地回归测试使用 `python3 remake/tests/test_stats.py`。
