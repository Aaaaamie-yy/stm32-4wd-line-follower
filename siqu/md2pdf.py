"""将 Markdown 文件转换为 PDF（fpdf2 + 中文支持）"""
import re, os, sys

# 强制 UTF-8 输出
sys.stdout.reconfigure(encoding="utf-8", errors="replace")

from fpdf import FPDF

MD_FILE = os.path.join(os.path.dirname(__file__), "四驱循迹小车代码解析.md")
PDF_FILE = os.path.join(os.path.dirname(__file__), "四驱循迹小车代码解析.pdf")

# ── 字体路径 ──
FONT_CJK  = r"C:\Windows\Fonts\msyh.ttc"      # 微软雅黑（正文）
FONT_BOLD = r"C:\Windows\Fonts\msyhbd.ttc"    # 微软雅黑粗体
FONT_MONO = r"C:\Windows\Fonts\msyh.ttc"      # 代码块也用雅黑（Consolas 无中文 glyph）


class MarkdownPDF(FPDF):
    def __init__(self):
        super().__init__()
        self.set_auto_page_break(True, 20)
        # 注册字体 (uni=True 已在新版 fpdf2 中默认，不再需要)
        self.add_font("CJK",  "",  FONT_CJK)
        self.add_font("CJK",  "B", FONT_BOLD)
        self.add_font("Mono", "",  FONT_MONO)

    def write_md(self, text: str):
        """逐段渲染 Markdown 文本"""
        lines = text.split("\n")
        i = 0
        in_code_block = False
        code_buf = []

        while i < len(lines):
            line = lines[i]

            # ── 代码块 ──
            if line.startswith("```"):
                if in_code_block:
                    self._render_code_block("\n".join(code_buf))
                    code_buf = []
                    in_code_block = False
                else:
                    in_code_block = True
                i += 1
                continue
            if in_code_block:
                code_buf.append(line)
                i += 1
                continue

            # ── 空行 ──
            if line.strip() == "":
                self.ln(4)
                i += 1
                continue

            # ── 分隔线 ──
            if line.strip() == "---":
                self._draw_hr()
                i += 1
                continue

            # ── 标题 ──
            m = re.match(r"^(#{1,4})\s+(.*)", line)
            if m:
                level = len(m.group(1))
                self._render_heading(m.group(2), level)
                i += 1
                continue

            # ── 表格 ──
            if line.startswith("|") and line.rstrip().endswith("|"):
                table_lines = []
                while i < len(lines) and lines[i].startswith("|"):
                    table_lines.append(lines[i])
                    i += 1
                self._render_table(table_lines)
                continue

            # ── 无序列表 ──
            m = re.match(r"^(\s*)[-*]\s+(.*)", line)
            if m:
                self._render_bullet(m.group(2), len(m.group(1)))
                i += 1
                continue

            # ── 有序列表 ──
            m = re.match(r"^(\s*)\d+\.\s+(.*)", line)
            if m:
                self._render_bullet(m.group(2), 0, numbered=True)
                i += 1
                continue

            # ── 引用块 ──
            if line.startswith(">"):
                self._render_blockquote(line.lstrip("> ").strip())
                i += 1
                continue

            # ── 普通段落 ──
            para_lines = []
            while (i < len(lines) and lines[i].strip()
                   and not lines[i].startswith(("#", "|", "```", "-", ">"))):
                para_lines.append(lines[i])
                i += 1
            if para_lines:
                self._render_paragraph(" ".join(para_lines))
            else:
                i += 1

        if code_buf:
            self._render_code_block("\n".join(code_buf))

    # ─── 各元素渲染 ───

    def _render_heading(self, title: str, level: int):
        sizes = {1: 18, 2: 14, 3: 12, 4: 11}
        self.ln(4)
        self.set_font("CJK", "B", sizes.get(level, 11))
        colors = {1: (0,0,0), 2: (30,30,30), 3: (60,60,60)}
        self.set_text_color(*colors.get(level, (80,80,80)))
        self.cell(0, sizes.get(level, 11) * 0.45, title, new_x="LMARGIN", new_y="NEXT")
        if level <= 2:
            self.set_draw_color(*{1:(0,0,0), 2:(180,180,180)}.get(level, (200,200,200)))
            self.set_line_width(0.4 if level == 1 else 0.2)
            y = self.get_y()
            self.line(self.l_margin, y, self.w - self.r_margin, y)
            self.ln(3)
        self.ln(2)
        self.set_text_color(34, 34, 34)

    def _render_paragraph(self, text: str):
        self.set_font("CJK", "", 10.5)
        self.set_text_color(34, 34, 34)
        self._write_rich(text)
        self.ln(5)

    def _render_bullet(self, text: str, indent: int, numbered: bool = False):
        self.set_font("CJK", "", 10.5)
        self.set_text_color(34, 34, 34)
        left = self.l_margin + 10 + indent
        marker = "  —" if numbered else "  •"
        self.set_x(left)
        w = self.get_string_width(marker)
        self.cell(w, 5.5, marker)
        self._write_rich(text)
        self.ln(5)

    def _render_code_block(self, code: str):
        self.ln(2)
        code_lines = code.split("\n")
        self.set_font("Mono", "", 7.5)
        line_h = 4.0
        box_w = self.w - self.l_margin - self.r_margin
        box_h = len(code_lines) * line_h + 6

        if self.get_y() + box_h > self.h - self.b_margin:
            self.add_page()

        y0, x0 = self.get_y(), self.l_margin

        # 浅灰背景
        self.set_fill_color(247, 247, 247)
        self.rect(x0, y0, box_w, box_h, "F")
        # 左侧蓝色竖线
        self.set_fill_color(74, 144, 217)
        self.rect(x0, y0, 2.5, box_h, "F")

        self.set_text_color(51, 51, 51)
        for j, cl in enumerate(code_lines):
            self.set_xy(x0 + 6, y0 + 3 + j * line_h)
            display = cl.replace("\t", "    ")
            if len(display) > 105:
                display = display[:105] + "..."
            self.cell(box_w - 8, line_h, display)

        self.set_y(y0 + box_h + 3)
        self.set_text_color(34, 34, 34)

    def _render_table(self, lines: list):
        if len(lines) < 2:
            return
        self.ln(2)
        rows = []
        for ln in lines:
            cells = [c.strip() for c in ln.strip().strip("|").split("|")]
            rows.append(cells)
        # 跳过分隔符行 (--- | ---)
        filtered = [r for r in rows if not all(re.match(r"^[-:]+$", c) for c in r)]
        if not filtered:
            return

        ncols = max(len(r) for r in filtered)
        col_w = (self.w - self.l_margin - self.r_margin) / ncols

        for ri, row in enumerate(filtered):
            if self.get_y() > self.h - self.b_margin - 20:
                self.add_page()
            y0 = self.get_y()
            if ri == 0:
                self.set_fill_color(232, 232, 232)
                self.set_font("CJK", "B", 9)
            else:
                self.set_fill_color(255, 255, 255)
                self.set_font("CJK", "", 9)

            for ci, cell in enumerate(row[:ncols]):
                self.set_xy(self.l_margin + ci * col_w, y0)
                self.cell(col_w, 7, cell, border=1, fill=True)
            self.set_y(y0 + 7)
        self.ln(4)

    def _render_blockquote(self, text: str):
        y0 = self.get_y()
        x0 = self.l_margin
        self.set_fill_color(200, 200, 200)
        self.rect(x0, y0, 3, 7, "F")
        self.set_font("CJK", "", 10)
        self.set_text_color(85, 85, 85)
        self.set_xy(x0 + 6, y0 + 0.5)
        self.cell(self.w - x0 - self.r_margin - 6, 6, text)
        self.set_y(y0 + 8)
        self.set_text_color(34, 34, 34)

    def _draw_hr(self):
        self.ln(2)
        self.set_draw_color(200, 200, 200)
        self.set_line_width(0.2)
        y = self.get_y()
        self.line(self.l_margin, y, self.w - self.r_margin, y)
        self.ln(4)

    def _write_rich(self, text: str):
        """富文本：处理 **加粗** 和 `行内代码`"""
        parts = re.split(r"(`[^`]+`|\*\*[^*]+\*\*)", text)
        for part in parts:
            if part.startswith("`") and part.endswith("`"):
                self.set_font("Mono", "", 8.5)
                self.set_text_color(180, 40, 40)
                self.write(5.5, part[1:-1])
                self.set_text_color(34, 34, 34)
            elif part.startswith("**") and part.endswith("**"):
                self.set_font("CJK", "B", 10.5)
                self.write(5.5, part[2:-2])
            else:
                self.set_font("CJK", "", 10.5)
                self.write(5.5, part)


def main():
    with open(MD_FILE, "r", encoding="utf-8") as f:
        md_text = f.read()

    pdf = MarkdownPDF()
    pdf.set_margin(20)
    pdf.add_page()
    pdf.write_md(md_text)

    pdf.output(PDF_FILE)
    print(f"PDF 已生成: {PDF_FILE}")


if __name__ == "__main__":
    main()
