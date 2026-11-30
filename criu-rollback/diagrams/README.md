# diagrams：进程级的图在哪里

两本手册已合成一本，进程级各章的图和沙箱级的放在一起，都在 [`rollback/docs/img/`](../../rollback/docs/img/)，格式是 SVG，正文里用 `![说明](img/NN-k-名字.svg)` 引用，`NN` 是现在的章号。这个目录里只放这一页说明。

- **画图脚本：** 每张图都由 [`rollback/tools/figures/`](../../rollback/tools/figures/README.md) 里的一个脚本生成，进程级的是 `draw_criu_<章>.py`（`<章>` 是合并之前的章号）。不要手改 SVG。
- **改图：** 先改脚本，再重跑脚本。数据图的数字集中写在脚本开头，并注明了出处。重测之后，先改正文里的表格，再改脚本开头的数字。
- **看图：** GitHub 网页和 VS Code 的 Markdown 预览会直接显示这些 SVG。单文件 HTML 版（[`rollback/dist/`](../../rollback/dist/)）把图内嵌进了文件里。

正文里不使用 mermaid 代码块，出现了 `bash rollback/tools/build.sh` 会报错。
