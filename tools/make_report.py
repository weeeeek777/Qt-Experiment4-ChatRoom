# -*- coding: utf-8 -*-
"""
实验四 实验报告生成脚本
=========================
把「实验4-多线程程序设计_2026秋.docx」模板填写成完整实验报告。

用法：
    python tools/make_report.py
可选参数：
    --template <模板 docx>  --output <输出 docx>  --shots <截图目录>

报告中的所有代码片段都从当前工程源码中直接截取，Git 日志与测试结果也取自
工程内的真实文件，避免手抄造成内容与代码不一致。
"""

import argparse
import os
import subprocess
import sys

import docx
from docx.enum.table import WD_ALIGN_VERTICAL
from docx.enum.text import WD_ALIGN_PARAGRAPH
from docx.oxml import OxmlElement
from docx.opc.constants import RELATIONSHIP_TYPE as RT
from docx.oxml.ns import qn
from docx.shared import Cm, Pt, RGBColor

# ---------------------------------------------------------------------------
# 常量
# ---------------------------------------------------------------------------
STUDENT_NAME = "罗彬"
STUDENT_ID = "2024414290324"
STUDENT_CLASS = "软件三班"
LAB_DATE = "2026-12-17"

HERE = os.path.dirname(os.path.abspath(__file__))
PROJECT_DIR = os.path.dirname(HERE)
WORKSPACE_DIR = os.path.dirname(PROJECT_DIR)

BODY_FONT = "宋体"
CODE_FONT = "Consolas"
BODY_SIZE = Pt(12)
CODE_SIZE = Pt(9)
CAPTION_SIZE = Pt(9)

# 正文单元格宽约 18.3cm，留一点余量
W_TABLE_IMG = Cm(15.0)


# ---------------------------------------------------------------------------
# 小工具（与实验三报告保持一致）
# ---------------------------------------------------------------------------
def set_run_font(run, name=BODY_FONT, size=BODY_SIZE, bold=False, color=None):
    run.font.name = name
    run.font.size = size
    run.bold = bold
    if color is not None:
        run.font.color.rgb = color
    rpr = run._element.get_or_add_rPr()
    rfonts = rpr.find(qn("w:rFonts"))
    if rfonts is None:
        rfonts = OxmlElement("w:rFonts")
        rpr.append(rfonts)
    rfonts.set(qn("w:ascii"), name)
    rfonts.set(qn("w:hAnsi"), name)
    rfonts.set(qn("w:eastAsia"), BODY_FONT if name == CODE_FONT else name)


def shade(paragraph, fill="F2F2F2"):
    ppr = paragraph._p.get_or_add_pPr()
    shd = OxmlElement("w:shd")
    shd.set(qn("w:val"), "clear")
    shd.set(qn("w:color"), "auto")
    shd.set(qn("w:fill"), fill)
    anchor = None
    for tag in ("w:tabs", "w:spacing", "w:ind", "w:jc"):
        anchor = ppr.find(qn(tag))
        if anchor is not None:
            break
    if anchor is not None:
        anchor.addprevious(shd)
    else:
        ppr.append(shd)


def disable_grid_snap(paragraph):
    ppr = paragraph._p.get_or_add_pPr()
    snap = OxmlElement("w:snapToGrid")
    snap.set(qn("w:val"), "0")
    anchor = ppr.find(qn("w:spacing"))
    if anchor is not None:
        anchor.addprevious(snap)
    else:
        ppr.append(snap)


def set_table_borders(table, size=4, color="BFBFBF"):
    tbl = table._tbl
    tblpr = tbl.tblPr
    borders = OxmlElement("w:tblBorders")
    for edge in ("top", "left", "bottom", "right", "insideH", "insideV"):
        element = OxmlElement("w:%s" % edge)
        element.set(qn("w:val"), "single")
        element.set(qn("w:sz"), str(size))
        element.set(qn("w:space"), "0")
        element.set(qn("w:color"), color)
        borders.append(element)
    tblpr.append(borders)


def set_table_fixed(table, widths):
    tblpr = table._tbl.tblPr
    layout = OxmlElement("w:tblLayout")
    layout.set(qn("w:type"), "fixed")
    tblpr.append(layout)
    table.autofit = False
    for i, width in enumerate(widths):
        table.columns[i].width = width
        for row in table.rows:
            row.cells[i].width = width
    trpr = table.rows[0]._tr.get_or_add_trPr()
    header = OxmlElement("w:tblHeader")
    header.set(qn("w:val"), "true")
    trpr.append(header)


class ReportBuilder:
    """在一个 table cell（报告正文单元格）里顺序追加内容。"""

    def __init__(self, cell):
        self.cell = cell

    def h1(self, text):
        p = self.cell.add_paragraph()
        disable_grid_snap(p)
        p.paragraph_format.space_before = Pt(10)
        p.paragraph_format.space_after = Pt(4)
        p.paragraph_format.line_spacing = 1.2
        set_run_font(p.add_run(text), size=Pt(13), bold=True, color=RGBColor(0x00, 0x00, 0x00))
        return p

    def h2(self, text):
        p = self.cell.add_paragraph()
        disable_grid_snap(p)
        p.paragraph_format.space_before = Pt(8)
        p.paragraph_format.space_after = Pt(2)
        p.paragraph_format.line_spacing = 1.2
        set_run_font(p.add_run(text), size=Pt(12), bold=True, color=RGBColor(0x00, 0x00, 0x00))
        return p

    def body(self, text, indent=True):
        p = self.cell.add_paragraph()
        disable_grid_snap(p)
        p.paragraph_format.space_before = Pt(0)
        p.paragraph_format.space_after = Pt(3)
        p.paragraph_format.line_spacing = 1.3
        if indent:
            p.paragraph_format.first_line_indent = Pt(24)
        p.alignment = WD_ALIGN_PARAGRAPH.JUSTIFY
        set_run_font(p.add_run(text))
        return p

    def bullet(self, text):
        p = self.cell.add_paragraph()
        disable_grid_snap(p)
        p.paragraph_format.space_before = Pt(0)
        p.paragraph_format.space_after = Pt(2)
        p.paragraph_format.left_indent = Pt(18)
        p.paragraph_format.line_spacing = 1.25
        set_run_font(p.add_run("· " + text))
        return p

    def code(self, text, caption=None):
        p = self.cell.add_paragraph()
        disable_grid_snap(p)
        p.alignment = WD_ALIGN_PARAGRAPH.LEFT
        p.paragraph_format.space_before = Pt(3)
        p.paragraph_format.space_after = Pt(1)
        p.paragraph_format.line_spacing = 1.05
        p.paragraph_format.left_indent = Pt(12)
        p.paragraph_format.right_indent = Pt(6)
        shade(p)
        lines = text.strip("\n").split("\n")
        for i, line in enumerate(lines):
            run = p.add_run(line)
            set_run_font(run, name=CODE_FONT, size=CODE_SIZE)
            if i != len(lines) - 1:
                run.add_break()
        if caption:
            cap = self.cell.add_paragraph()
            disable_grid_snap(cap)
            cap.paragraph_format.space_before = Pt(1)
            cap.paragraph_format.space_after = Pt(6)
            cap.alignment = WD_ALIGN_PARAGRAPH.CENTER
            set_run_font(cap.add_run(caption), size=CAPTION_SIZE,
                         color=RGBColor(0x00, 0x00, 0x00))
        return p

    def image(self, path, caption, width=None):
        if not os.path.exists(path):
            raise FileNotFoundError(path)
        p = self.cell.add_paragraph()
        disable_grid_snap(p)
        p.alignment = WD_ALIGN_PARAGRAPH.CENTER
        p.paragraph_format.space_before = Pt(4)
        p.paragraph_format.space_after = Pt(2)
        p.paragraph_format.line_spacing = 1.0
        p.paragraph_format.keep_with_next = True
        p.add_run().add_picture(path, width=width or W_TABLE_IMG)
        cap = self.cell.add_paragraph()
        disable_grid_snap(cap)
        cap.alignment = WD_ALIGN_PARAGRAPH.CENTER
        cap.paragraph_format.space_before = Pt(0)
        cap.paragraph_format.space_after = Pt(8)
        set_run_font(cap.add_run(caption), size=CAPTION_SIZE, color=RGBColor(0x00, 0x00, 0x00))

    def table(self, header, rows, widths=None, caption=None, font_size=Pt(9)):
        t = self.cell.add_table(rows=1, cols=len(header))
        set_table_borders(t)
        t.autofit = True
        hdr = t.rows[0].cells
        for i, text in enumerate(header):
            hdr[i].text = ""
            p = hdr[i].paragraphs[0]
            p.alignment = WD_ALIGN_PARAGRAPH.CENTER
            p.paragraph_format.space_after = Pt(1)
            set_run_font(p.add_run(text), size=font_size, bold=True)
            shade(p, "E7E6E6")
            hdr[i].vertical_alignment = WD_ALIGN_VERTICAL.CENTER
        for row in rows:
            cells = t.add_row().cells
            for i, text in enumerate(row):
                cells[i].text = ""
                p = cells[i].paragraphs[0]
                disable_grid_snap(p)
                p.paragraph_format.space_after = Pt(1)
                p.paragraph_format.line_spacing = 1.05
                if i > 0 and len(str(text)) < 12:
                    p.alignment = WD_ALIGN_PARAGRAPH.CENTER
                set_run_font(p.add_run(str(text)), size=font_size)
                cells[i].vertical_alignment = WD_ALIGN_VERTICAL.CENTER
        if widths:
            set_table_fixed(t, widths)
        if caption:
            cap = self.cell.add_paragraph()
            disable_grid_snap(cap)
            cap.alignment = WD_ALIGN_PARAGRAPH.CENTER
            cap.paragraph_format.space_before = Pt(2)
            cap.paragraph_format.space_after = Pt(8)
            set_run_font(cap.add_run(caption), size=CAPTION_SIZE,
                         color=RGBColor(0x00, 0x00, 0x00))
        return t


# ---------------------------------------------------------------------------
# 读取工程内容
# ---------------------------------------------------------------------------
def read_lines(rel_path):
    with open(os.path.join(PROJECT_DIR, rel_path), encoding="utf-8") as handle:
        return handle.read().splitlines()


def read_code(rel_path, start, end):
    """按 1 起始的行号截取源码片段（含首尾行）。"""
    lines = read_lines(rel_path)
    if start < 1 or end > len(lines) or start > end:
        raise ValueError("行号越界: %s %s-%s（共 %s 行）" % (rel_path, start, end, len(lines)))
    return "\n".join(lines[start - 1:end])


def read_text(rel_path):
    with open(os.path.join(PROJECT_DIR, rel_path), encoding="utf-8") as handle:
        return handle.read()


def git_command(args, cwd):
    try:
        out = subprocess.run(["git"] + args, cwd=cwd, capture_output=True, text=True,
                             encoding="utf-8", creationflags=0x08000000)
        if out.returncode == 0:
            return out.stdout
    except Exception as exc:  # noqa: BLE001
        print("执行 git 失败：%s" % exc)
    return ""


def git_log_entries():
    out = git_command(
        ["log", "--pretty=format:%h|%ad|%s", "--date=format:%Y-%m-%d %H:%M", "--reverse"],
        PROJECT_DIR)
    entries = []
    for line in out.splitlines():
        parts = line.split("|", 2)
        if len(parts) == 3:
            entries.append(parts)
    return entries


def git_remote_url():
    url = git_command(["config", "--get", "remote.origin.url"], PROJECT_DIR).strip()
    if url.endswith(".git"):
        url = url[:-4]
    return url


def git_short_hash():
    return git_command(["rev-parse", "--short", "HEAD"], PROJECT_DIR).strip()


# ---------------------------------------------------------------------------
# 填写封面、保留模板说明
# ---------------------------------------------------------------------------
def fill_header(table):
    row1 = table.rows[1].cells
    row2 = table.rows[2].cells

    def put(cell, text, size=Pt(12)):
        p = cell.paragraphs[0]
        for run in list(p.runs):
            run._element.getparent().remove(run._element)
        p.alignment = WD_ALIGN_PARAGRAPH.CENTER
        set_run_font(p.add_run(text), size=size, bold=False)

    put(row1[1], STUDENT_NAME)
    put(row1[3], STUDENT_ID, Pt(10))
    put(row1[5], STUDENT_CLASS)
    put(row2[3], LAB_DATE, Pt(10.5))


def fix_cover(document):
    for paragraph in document.paragraphs:
        if paragraph.text.strip() == "实验报告模板":
            for run in paragraph.runs:
                run.text = ""
            if paragraph.runs:
                paragraph.runs[0].text = "实验报告"
            else:
                paragraph.add_run("实验报告")
        if "学期：2024年秋季" in paragraph.text:
            for run in paragraph.runs:
                run.text = run.text.replace("学期：2024年秋季", "学期：2026年秋季")
            # 若模板把文字拆在多个 run 里，兜底整段重写
            if "学期：2026年秋季" not in paragraph.text:
                text = paragraph.text.replace("学期：2024年秋季", "学期：2026年秋季")
                for run in paragraph.runs:
                    run.text = ""
                if paragraph.runs:
                    paragraph.runs[0].text = text
                else:
                    paragraph.add_run(text)


def clear_body_cell(cell, keep=29):
    """保留模板前 keep 段（实验目标/条件/内容/要求），删除后续占位段落。"""
    paragraphs = cell.paragraphs
    for p in paragraphs[keep:]:
        p._element.getparent().remove(p._element)
    for p in cell.paragraphs:
        disable_grid_snap(p)
        p.paragraph_format.space_before = Pt(0)
        p.paragraph_format.space_after = Pt(2)
        p.paragraph_format.line_spacing = 1.25


def remove_reference_images(cell):
    """删除模板中的参考界面图片及标签，报告里的截图全部由本机实际运行获取。"""
    for p in list(cell.paragraphs):
        element = p._element
        has_image = bool(element.findall(".//" + qn("w:drawing")) or
                         element.findall(".//" + qn("w:pict")))
        if has_image or p.text.strip() in ("客户端页面", "服务器页面"):
            element.getparent().remove(element)

    for p in cell.paragraphs:
        if "界面设计可以参考" in p.text:
            for run in list(p.runs):
                run._element.getparent().remove(run._element)
            run = p.add_run("界面设计参考任务书布局并结合本机实际运行进行优化；"
                            "本报告中的全部运行截图均由本机程序窗口实时获取。")
            set_run_font(run, color=RGBColor(0, 0, 0))


def update_environment(cell):
    """把模板中的软件条件改成实际实验环境。"""
    for p in cell.paragraphs:
        if p.text.startswith("软件条件："):
            for run in p.runs:
                run.text = ""
            if p.runs:
                p.runs[0].text = "软件条件：Qt 6.11.2（msvc2022_64），Visual Studio 2022，CMake 3.21+，Git"
            else:
                p.add_run("软件条件：Qt 6.11.2（msvc2022_64），Visual Studio 2022，CMake 3.21+，Git")
        if p.text.startswith("系统要求："):
            for run in p.runs:
                run.text = ""
            if p.runs:
                p.runs[0].text = "系统要求：Windows 11 64 位（本实验实际运行环境）"
            else:
                p.add_run("系统要求：Windows 11 64 位（本实验实际运行环境）")


# ---------------------------------------------------------------------------
# 正文
# ---------------------------------------------------------------------------
def build_steps(b, shots):
    b.h1("实验步骤及结果")
    b.body("本实验在 Windows 11 上完成，使用 Qt 6.11.2（msvc2022_64）、Visual Studio 2022 "
           "的 MSVC 编译器和 CMake 3.21+。工程源码位于 D:\\qt应用\\实验四\\ChatRoom，"
           "主要可执行程序为 ChatServerApp 与 ChatClientApp。下面按任务书的七个步骤记录实现过程、"
           "关键代码和运行结果。")

    # ---------------- 1 ----------------
    b.h2("1. 创建 subdirs 项目并设计界面")
    b.body("工程用 CMake 组织为 subdirs 形式的模块化项目（与 qmake 的 subdirs 等价），"
           "顶层 CMakeLists 只负责公共设置和 add_subdirectory，具体代码拆分到五个子目录："
           "shared 放协议，server 放服务器，client 放客户端，tests 放自动化测试，"
           "tools 放截图、录屏和视频编码等验证工具。这样协议层被服务器、客户端和测试共同链接，"
           "避免三处各写一份 JSON 字段名而出现协议不一致。")
    b.code(read_code("CMakeLists.txt", 1, 22),
           "代码 1　顶层 CMakeLists.txt（subdirs 结构与编译选项）")
    b.table(
        ["模块目录", "构建目标", "职责"],
        [
            ["shared", "chat_shared 静态库", "一行一个 JSON 的聊天协议、消息构造与字段校验"],
            ["server", "chat_server + ChatServerApp", "QTcpServer、线程池会话、用户表、服务器日志界面"],
            ["client", "chat_client + ChatClientApp", "非阻塞 QTcpSocket 客户端核心、登录/聊天界面"],
            ["tests", "ChatTests", "QtTest 自动化测试：协议、并发、异常与界面冒烟"],
            ["tools", "ChatScreenshots / ChatDemo / ChatVideoEncoder", "真实窗口截图、演示录制与 MP4 编码"],
        ],
        widths=[Cm(2.6), Cm(5.6), Cm(8.7)],
        caption="表 1　工程模块划分")

    b.body("界面按任务书参考截图采用简洁布局。客户端使用 QStackedWidget 在登录页和聊天页之间切换："
           "顶部是写有“罗彬的聊天室（2024414290324）”的绿色横幅；登录页居中一张小卡片，包含服务器 IP、"
           "端口、昵称和登录按钮；聊天页左侧是消息区，右侧是在线用户列表（自己以 * 标记），底部是"
           "私聊对象下拉框、消息输入框、发送和退出按钮。服务器界面是白底：顶部为端口输入框、启动/停止/"
           "清空日志按钮和运行状态，下一行是服务器日志与在线人数、活动连接、线程池统计，日志区实时追加。")
    b.image(os.path.join(shots, "01_login.png"),
            "图 1　客户端登录页（真实程序窗口，顶部绿色横幅显示“罗彬的聊天室（2024414290324）”）")
    b.image(os.path.join(shots, "02_chat_broadcast.png"),
            "图 2　三个客户端同时在线时的广播聊天界面（右侧用户列表显示 3 人，自己以 * 标记，消息不重复不遗漏）")
    b.code(read_code("client/clientwindow.cpp", 62, 71),
           "代码 2　客户端顶部横幅：显示“罗彬的聊天室（2024414290324）”")
    b.code(read_code("client/clientwindow.cpp", 138, 188),
           "代码 3　聊天页布局：消息区、在线用户列表、私聊目标与输入区")

    # ---------------- 2 ----------------
    b.h2("2. 实现基本的槽函数原型及辅助调试功能")
    b.body("本实验先在头文件里把信号与槽的原型定义清楚，再填实现。服务器端连接对象的收发"
           "工作由工作线程承担，因此会话对象不直接修改用户表，而是把登录、消息、私聊、退出、"
           "协议错误和断开等事件通过信号发给主线程的 ChatServer；客户端网络核心 ChatClient 则把"
           "连接、登录、消息、用户列表、错误等结果统一通过信号交给界面。这样槽函数的输入输出"
           "边界清晰，调试时也能从日志定位是哪一层出的问题。")
    b.code(read_code("server/clientsession.h", 40, 46),
           "代码 4　ClientSession 向主线程发出的信号原型")
    b.code(read_code("client/chatclient.h", 43, 56),
           "代码 5　ChatClient 向界面发出的信号原型")
    b.code(read_code("server/chatserver.cpp", 169, 182),
           "代码 6　信号与槽跨线程连接：统一指定 Qt::QueuedConnection")
    b.body("辅助调试手段主要有四类。第一，服务器每次启动、接入连接、登录、广播、私聊、"
           "协议错误、用户退出和停止都会写入带毫秒时间戳的日志（appendLog），同时追加到 logs/server_*.log 文件。"
           "第二，客户端把“拒绝连接、找不到主机、连接超时、连接中断、登录失败”等网络错误翻译成中文，"
           "直接显示在登录页的内联状态区，不弹出阻塞界面的模态框。第三，QtTest 自动化测试会构造"
           "真实 TCP 连接和真实窗口，核对信号数量、用户列表快照和日志文本。第四，"
           "tools 下的 ChatScreenshots、ChatDemo 工具可以重放固定流程并抓取真实窗口画面，"
           "用于报告和测试视频。")
    b.image(os.path.join(shots, "05_login_duplicate.png"),
            "图 3　重名登录的内联错误提示（登录页不跳转，按钮恢复可用，便于立即修改昵称）")
    b.body("在编写槽函数时也刻意做了防御：服务器端的登录、消息、私聊处理函数都先按 sessionId "
           "查找会话，再检查会话是否已登录；消息发送者的昵称由服务器根据会话身份填写，而不是读取"
           "客户端 JSON 里的 sender 字段。这为后面编写伪造字段测试和异常断线测试打好了基础。")

    # ---------------- 3 ----------------
    b.h2("3. 服务器基本通讯实现")
    b.body("服务器没有采用“主线程 QTcpServer + 每连接一个 QTcpSocket 留在主线程”的简单写法，"
           "而是继承 QTcpServer 并重写 incomingConnection(qintptr)，在新连接到来时把原生 socket "
           "描述符直接交给 QThreadPool 中的一个 ClientSession（继承 QObject 和 QRunnable）。"
           "每个 ClientSession 在自己的 run() 线程里创建并独占一个局部 QTcpSocket，用 "
           "setSocketDescriptor 接管连接，随后用 waitForReadyRead(40ms) 进行阻塞收发。"
           "QTcpSocket 始终只在工作线程创建、读取、写入和销毁，满足 Qt 对 QObject 线程亲和性的要求。")
    b.code(read_code("server/chatserver.cpp", 15, 39),
           "代码 7　重写 incomingConnection：把描述符交给线程池；线程池上限 32、空闲线程 30 秒过期")
    b.code(read_code("server/chatserver.cpp", 160, 191),
           "代码 8　handleIncoming：创建会话并连接到主线程槽函数，然后启动 QRunnable")
    b.body("主线程与工作线程共享的数据只有每个会话的发送队列和停止标志。enqueueFrame() 在互斥量"
           "保护下把编码后的 JSON 帧放入队列；工作线程在每轮循环里用 swap 把队列取空后再写出，"
           "避免长时间占用锁。停止时由主线程先入队 shutdown 通知，再调用 requestStop() 设置原子"
           "停止标志和原因；工作线程退出循环前会把队列里剩余的帧写完（包括错误原因、停服通知），"
           "然后断开连接并发出 disconnected 信号，因此主线程能收到明确的退出原因。")
    b.code(read_code("server/clientsession.cpp", 22, 50),
           "代码 9　线程安全的发送队列：QMutex 保护的 enqueueFrame 与 writePending")
    b.code(read_code("server/clientsession.cpp", 64, 113),
           "代码 10　ClientSession::run()：在池线程内创建局部 QTcpSocket，循环读帧、写队列")
    b.body("服务器界面每 500 毫秒刷新一次“线程池工作线程 / 最多线程数”，并在顶部右侧明确显示"
           "“服务器运行中  0.0.0.0:端口”或“服务器已停止”。启动失败（如端口被占用）时界面会显示"
           "“启动失败，详见日志”，把错误写入日志而不是静默失败。")
    b.image(os.path.join(shots, "04_server_running.png"),
            "图 4　服务器运行界面：运行状态、在线人数、活动连接与线程池统计，日志实时输出")

    # ---------------- 4 ----------------
    b.h2("4. 客户端基本通讯实现")
    b.body("客户端 ChatClient 在界面线程里使用非阻塞 QTcpSocket，连接、读取、断开全部由事件循环"
           "驱动，没有任何 waitForConnected()、waitForReadyRead() 之类的阻塞调用，所以收发消息时界面"
           "不会卡死。网络核心用 Disconnected、Connecting、LoggingIn、LoggedIn 四个状态描述连接"
           "过程，连接和登录各有一个默认 5 秒的 QTimer 超时保护。")
    b.code(read_code("client/chatclient.cpp", 71, 104),
           "代码 11　connectToServer：参数校验、清理旧连接、进入 Connecting 并发起异步连接")
    b.code(read_code("client/chatclient.cpp", 275, 308),
           "代码 12　onSocketDisconnected：按状态给出不同原因，服务器停服时优先使用 shutdown 文本")
    b.code(read_code("client/chatclient.cpp", 12, 29),
           "代码 13　socketErrorText：把 Qt 的英文网络错误翻译成面向用户的中文提示")
    b.body("连接失败、登录失败、被服务器断开分别通过 connectionFailed、loginFailed、"
           "disconnectedFromServer 信号交给界面，界面统一回到登录页并用红色内联文字显示原因。"
           "主动点击“退出”时，客户端先发送 logout 帧，再把状态改为 Disconnected 后断开，"
           "并通过 m_ignoreSocketSignals 避免把主动退出误报成异常断线；见下一节与测试部分。")
    b.image(os.path.join(shots, "10_connect_failed.png"),
            "图 5　服务器未启动时的客户端连接失败提示（内联红字，不弹模态框、不卡死界面）")

    # ---------------- 5 ----------------
    b.h2("5. 服务器解析 JSON 数据")
    b.body("通信协议为一行一个紧凑 JSON 对象，以换行符结束。服务器对每一行先调用 "
           "ChatProtocol::parseLine()：限制单行不超过 64KB、检查 JSON 语法、检查顶层是对象、"
           "检查 type 是非空字符串。随后按 type 分发，只有协议允许的字段会被读取，字段类型"
           "不对就按协议错误断开。编码使用 QJsonDocument::Compact 加换行，保证客户端和服务器"
           "都能用缓冲区里是否出现换行符来分帧，不会把两条消息粘在一起或把一条消息拆开。")
    b.table(
        ["方向", "type", "字段", "说明"],
        [
            ["客户端→服务器", "login", "username", "登录；昵称非空、不超过 20 字符、不能有空白/控制字符/双引号"],
            ["客户端→服务器", "message", "text", "广播消息；正文非空、不超过 2000 字符"],
            ["客户端→服务器", "private", "to, text", "私聊；服务器校验目标在线后只中转给目标并回显给发送者"],
            ["客户端→服务器", "logout", "—", "主动退出，服务器随后以断开事件清理用户"],
            ["服务器→客户端", "login_ok", "username, users", "登录成功并携带完整用户列表"],
            ["服务器→客户端", "login_error", "reason", "昵称非法或重名，发送后断开该连接"],
            ["服务器→客户端", "userlist", "users", "用户列表变更，所有在线客户端收到同一份快照"],
            ["服务器→客户端", "user_joined / user_left", "username", "有用户加入/离开，供界面提示"],
            ["服务器→客户端", "message / private", "sender, text, time / sender, to, …", "广播与私聊帧"],
            ["服务器→客户端", "system / error / shutdown", "text, time 等", "系统提示、错误提示、停服通知"],
        ],
        widths=[Cm(2.5), Cm(3.1), Cm(3.4), Cm(7.8)],
        caption="表 2　聊天室 JSON 行协议")
    b.code(read_code("shared/chatprotocol.cpp", 16, 40),
           "代码 14　parseLine：64KB 限制、JSON 语法检查、对象与 type 字段检查")
    b.body("服务器登录处理会检查昵称合法性并拒绝重名；成功后先把成功帧发给该客户端，再用同一份"
           "m_users 快照向所有在线用户广播 userlist、向其他人广播 user_joined、向所有人广播 system，"
           "因此不会出现有的客户端多一个用户、有的少一个用户的情况。广播处理中服务器忽略客户端"
           "自报的 sender 和 time，用自己的会话用户名和服务器时间重新构造帧，一次广播只构造一个"
           "QJsonObject，再逐个 enqueue 给所有会话。")
    b.code(read_code("server/chatserver.cpp", 231, 292),
           "代码 15　onLoginRequested 与 onMessageRequested：登录、广播与发送者身份防伪")
    b.code(read_code("server/chatserver.cpp", 330, 341),
           "代码 16　私聊关键路由：只发给目标并回显发送者，不广播给第三方")
    b.body("下面是真实运行中服务器页面的日志节选。日志前缀为 [HH:mm:ss.zzz] [LEVEL]，既显示在界面里，"
           "也同步追加写入 logs/server_*.log。可以看到广播条数、重名拒绝、未登录连接断开以及客户端"
           "异常掉线都被明确记录。")
    b.code("\n".join([
        "[20:00:05.766] [INFO] 新连接 #4 已接入线程池（活动线程 3/32）",
        "[20:00:05.819] [WARN] 连接 #4 登录被拒绝：昵称“luoo”已被使用，请更换一个",
        "[20:00:05.889] [INFO] 连接 #4 断开（登录被拒绝），该连接尚未登录",
        "[20:00:06.428] [INFO] 新连接 #5 已接入线程池（活动线程 3/32）",
        "[20:00:06.465] [INFO] 用户 ghost 登录成功（连接 #5），当前在线 4 人：luo、luoo、luooo、ghost",
        "[20:00:06.730] [INFO] 用户 ghost 下线（The remote host closed the connection），剩余在线 3 人",
    ]), "运行日志节选：重名登录拒绝与客户端异常断开（对应图 6）")
    b.image(os.path.join(shots, "06_server_abnormal_disconnect.png"),
            "图 6　重名登录与 ghost 客户端异常断开：服务器日志记录原因，在线列表回到 3 人")

    # ---------------- 6 ----------------
    b.h2("6. 客户端解析 JSON 数据与用户列表更新")
    b.body("客户端把从 QTcpSocket 读到的字节先追加到 m_buffer，再按 '\\n' 切出完整行；"
           "一行过长（超过 64KB）或 JSON 非法时立即把协议失败上报给界面并断开，避免缓冲区被"
           "恶意数据撑大。每条合法帧交给 handleFrame()，按 type 更新状态并发出相应信号："
           "login_ok 进入 LoggedIn；userlist 更新在线用户；message/private 渲染聊天内容；"
           "login_error、error、shutdown 给出提示。接收代码只读取自己认识的字段，未知 type 忽略，"
           "便于以后扩展协议。")
    b.code(read_code("client/chatclient.cpp", 135, 168),
           "代码 17　onReadyRead：缓冲、按换行分帧、64KB 限制与协议错误处理")
    b.code(read_code("client/chatclient.cpp", 170, 203),
           "代码 18　handleFrame 前半：login_ok / login_error / userlist 处理")
    b.code(read_code("client/chatclient.cpp", 215, 230),
           "代码 19　handleFrame 后半：message 与 private 帧转成界面信号")
    b.body("界面收到 userListChanged 后重建右侧列表：当前用户在昵称后加“*”并加粗，其他用户使用"
           "普通黑色字体；同时重建私聊下拉框。界面采用简洁风格，聊天页不显示在线人数、顶部状态行"
           "或加入/退出系统消息，成员变化只通过右侧列表体现。私聊下拉框第一项为“所有人”（data 为空），"
           "其余项为“私聊 → 用户名”；如果正在私聊的对象下线，下拉框自动切回所有人并在消息区提示，"
           "避免消息继续发给一个不在线的目标。所有聊天文本在拼进 QTextBrowser 的 HTML 之前都先 "
           "escapeHtml，因此输入内容即使包含尖括号或脚本标签也只会作为普通文本显示；广播和私聊"
           "不显示时间戳，发送者昵称为粗体，私聊标签为紫色。")
    b.code(read_code("client/clientwindow.cpp", 425, 466),
           "代码 20　onUserListChanged 与 updateTargetCombo：用户列表、* 标记与私聊目标同步更新")
    b.image(os.path.join(shots, "03_chat_private.png"),
            "图 7　私聊与用户列表：只有目标和发送者看到私聊内容，发送者回显带紫色标签")

    # ---------------- 7 ----------------
    b.h2("7. 处理客户退出及多客户端用户列表")
    b.body("客户退出分两种：主动退出和异常断开。主动退出时客户端发送 logout 帧后断开；"
           "异常断开时 TCP 连接直接关闭或被对端重置。服务端在这两种情况下都会由工作线程发出带有"
           "原因字符串的 disconnected 信号，主线程的 onDisconnected() 统一把会话从 m_sessions 移除、"
           "从 m_users 和 m_userIds 删除昵称，然后用同一份 m_users 快照广播 user_left、userlist 和 "
           "system。因为所有修改都在主线程完成、所有广播使用同一份快照，每个客户端最终看到的用户列表"
           "保持一致；用户再次登录时按“加入顺序”重新排进列表。")
    b.code(read_code("server/chatserver.cpp", 356, 379),
           "代码 21　onDisconnected：主动退出和异常断开共用的清理、列表广播逻辑")
    b.body("服务器停止时先关闭监听，再向已登录会话入队 shutdown 帧、请求停止，等待线程池退出后才"
           "删除会话。这里有一个容易忽略的竞态：如果 waitForDone(3000) 超时后立刻 deleteLater，"
           "工作线程可能仍在访问会话对象，造成悬空指针。当前实现会在超时后记录 WARN 并再次调用"
           "waitForDone() 直到全部线程结束，然后再删除会话，保证内存安全。")
    b.code(read_code("server/chatserver.cpp", 117, 158),
           "代码 22　stop()：停服通知、等待线程池、清理会话与记录结果")
    b.code(read_code("client/chatclient.cpp", 106, 123),
           "代码 23　客户端主动退出：先发 logout 再静默断开，不误报异常")
    b.image(os.path.join(shots, "07_after_user_left.png"),
            "图 8　luoo 主动退出后，luo 的在线用户列表由 3 人更新为 2 人")
    b.image(os.path.join(shots, "08_client_server_stopped.png"),
            "图 9　服务器停止后客户端自动回到登录页并显示“服务器已停止，连接已断开”")
    b.image(os.path.join(shots, "09_server_stopped.png"),
            "图 10　服务器停止后的界面：状态显示“服务器已停止”，在线人数与活动连接归零")
    b.body("此外还实现了两个选做功能：私聊（由服务器中转、只发给目标并回显发送者）以及"
           "线程池并发（QThreadPool 管理每连接会话，界面实时显示活动线程数）。测试中同时登录 12 个"
           "客户端时，服务器日志显示线程池 active=12、max=32，说明连接确实并发分布在线程池中。")


def build_git_section(b):
    b.h1("Github 日志")
    entries = git_log_entries()
    remote = git_remote_url()
    if remote:
        b.body("本实验源码已提交到 GitHub 仓库 %s。下面的提交按时间顺序记录了从共享协议、服务器、"
               "客户端、测试，到构建脚本、截图/录屏工具和报告的完整开发过程；每次提交都对应一个"
               "可构建、可测试的阶段。" % remote)
    else:
        b.body("本实验源码在本地 Git 仓库中以多次有意义的提交完成，下面的提交按时间顺序记录了从"
               "共享协议、服务器、客户端、测试，到构建脚本、截图/录屏工具和报告的完整开发过程；"
               "每次提交都对应一个可构建、可测试的阶段。")
    if entries:
        b.table(["提交", "时间", "说明"],
                [[h, t, s] for h, t, s in entries],
                widths=[Cm(2.1), Cm(3.8), Cm(9.5)],
                caption="表 3　Git 提交记录")
        b.body("仓库中保存的 docs/git_log.txt 快照如下（静态快照不包含生成该文件之后的新提交）：")
        try:
            log_text = read_text("docs/git_log.txt").strip()
        except OSError:
            log_text = "\n".join("%s  %s  %s" % (h, t, s) for h, t, s in entries)
        b.code(log_text, "输出 1　docs/git_log.txt（Git 提交历史）")
    else:
        b.body("当前环境中未读取到 Git 日志，请先在 ChatRoom 目录执行 git log 查看。")


def test_report_excerpt():
    try:
        text = read_text("docs/test_report.txt")
    except OSError:
        return "(未找到 docs/test_report.txt)"
    keep = []
    for line in text.splitlines():
        if line.startswith("Config:") or line.startswith("QINFO") \
                or line.startswith("PASS") or line.startswith("Totals"):
            keep.append(line)
    return "\n".join(keep)


def build_test_section(b):
    b.h1("测试结果")
    b.body("测试分为两部分：一是 tests/chattests.cpp 中的 QtTest 自动化测试，使用真实 socket 连接"
           "内嵌 ChatServer（端口 0 由系统分配），同时用 ServerWindow 和 ClientWindow 做界面冒烟；"
           "二是 docs/demo_video.mp4 中由 ChatDemo 工具自动重放的真实窗口演示，覆盖多客户端、广播、"
           "用户列表变化、私聊、重名、异常断开、服务器停止与重启等场景。")
    b.body("自动化测试的运行方式为：在 ChatRoom 目录执行 scripts\\run_tests.bat，或在已构建后直接运行"
           "ChatTests.exe -o docs/test_report.txt,txt。测试使用 QT_QPA_PLATFORM=offscreen，不需要人工"
           "点击；QtTest 在 Windows 上默认按本机代码页写报告，run_tests.bat 会先把 GBK 结果转成 UTF-8，"
           "避免中文乱码。")
    b.table(
        ["序号", "测试用例", "场景与验证点"],
        [
            ["1", "testProtocolValidation", "JSON 行编码/解析、64KB 限制、昵称与消息长度/非法字符校验"],
            ["2", "testBroadcastToThreeClients", "3 个客户端在线，广播每个客户端恰好收到一次；伪造 sender 被服务器覆盖"],
            ["3", "testPrivateMessageRouting", "私聊只到目标和发送者回显，第三方收不到；给自己/离线目标报错"],
            ["4", "testNicknameRejection", "重名、空昵称、空格、超长、双引号均被拒绝，客户端得到原因"],
            ["5", "testActiveLogout", "客户端主动退出后，user_left/userlist/system 正确，其他人列表更新；同名可重登"],
            ["6", "testAbnormalDisconnect", "ghost 连接被 abort 后服务器仍存活、列表恢复；未登录连接断开不误报用户"],
            ["7", "testRapidMessages", "3 个客户端各连续发送 100 帧（共 300 条），无重复、无遗漏、无粘包"],
            ["8", "testMalformedFrames", "非法 JSON、未知 type、超 64KB、字段类型错误均被拒绝且不影响其他客户端"],
            ["9", "testStopAndRestart", "stop 通知所有客户端并断开；同端口重启后客户端可重新登录广播"],
            ["10", "testTwelveClients", "12 个客户端并发登录，用户列表最终一致，每个客户端收到完整广播"],
            ["11", "testChatClientCore", "ChatClient 状态机、信号、发送/私聊、主动退出静默、重连、停服原因"],
            ["12", "testChatClientConnectionFailureAndTimeout", "连接拒绝与登录超时给出中文提示，不卡死"],
            ["13", "testGuiClientSmoke", "真实窗口登录/广播/私聊/重名内联提示/退出/停服回登录页/事件循环不阻塞"],
        ],
        widths=[Cm(1.0), Cm(5.9), Cm(8.5)],
        caption="表 4　自动化测试用例（13 个功能测试 + initTestCase/cleanupTestCase）")
    b.body("运行结果：15 项全部 PASS，0 failed，0 skipped。输出文件中 GUI 冒烟测试通过 10ms 心跳计时器"
           "统计事件循环心跳，说明在收发消息、重名提示、退出和停止服务器的整个过程中界面事件循环没有被"
           "阻塞；12 个客户端并发时服务器日志记录线程池 active=12、max=32。少量 QWARN 来自 offscreen "
           "平台插件不提供窗口尺寸提示和字体目录，不影响测试结论。")
    b.code(test_report_excerpt().strip(), "输出 2　docs/test_report.txt 测试结果节选")
    b.body("这里重点对照任务书要求的“至少 3 类多客户端或异常测试”：")
    b.bullet("多客户端在线与广播：testBroadcastToThreeClients、testRapidMessages、testTwelveClients。"
             "3 个客户端同时在线时，广播消息在每个客户端出现且只出现一次；300 条快速消息全部收齐；"
             "12 个客户端并发时每个客户端最终用户列表与服务器一致，日志显示线程池 active=12、max=32。")
    b.bullet("客户端主动退出、异常断开与重名：testActiveLogout、testAbnormalDisconnect、"
             "testNicknameRejection。主动退出和 socket.abort() 两种路径都会广播 user_left 和新的 userlist，"
             "服务器继续正常接收其他客户端消息；未登录连接断开不会误删其他用户。")
    b.bullet("服务器关闭后重连与协议异常：testStopAndRestart、testMalformedFrames、"
             "testChatClientConnectionFailureAndTimeout。停服时客户端先收到 shutdown 文本再断开，"
             "同一端口重启后能重新登录并广播；非法 JSON/超长帧/字段类型错误只断开违规连接；"
             "服务器未启动或响应超时都有明确中文提示。")
    b.body("真实运行中与上述测试对应的服务器日志节选如下（来自图 4、图 6 和演示视频）：")
    b.code("\n".join([
        "[20:00:02.256] [INFO] 服务器已启动，监听 0.0.0.0:52022（线程池最多 32 个连接线程）",
        "[20:00:02.774] [INFO] 新连接 #1 已接入线程池（活动线程 0/32）",
        "[20:00:02.874] [INFO] 用户 luo 登录成功（连接 #1），当前在线 1 人：luo",
        "[20:00:03.026] [INFO] 用户 luoo 登录成功（连接 #2），当前在线 2 人：luo、luoo",
        "[20:00:03.180] [INFO] 用户 luooo 登录成功（连接 #3），当前在线 3 人：luo、luoo、luooo",
        "[20:00:03.618] [INFO] 广播 luo → 3 个客户端：你好",
        "[20:00:03.697] [INFO] 广播 luoo → 3 个客户端：大家好",
        "[20:00:03.775] [INFO] 广播 luooo → 3 个客户端：天气如何，吃了没",
        "[20:00:04.481] [INFO] 私聊 luo → luoo：周末有空吗",
        "[20:00:04.549] [INFO] 私聊 luoo → luo：有，去哪",
        "[20:00:05.819] [WARN] 连接 #4 登录被拒绝：昵称“luoo”已被使用，请更换一个",
        "[20:00:06.465] [INFO] 用户 ghost 登录成功（连接 #5），当前在线 4 人：luo、luoo、luooo、ghost",
        "[20:00:06.730] [INFO] 用户 ghost 下线（The remote host closed the connection），剩余在线 3 人",
        "[20:00:07.775] [INFO] 用户 luoo 请求退出聊天室",
        "[20:00:07.794] [INFO] 用户 luoo 下线（客户端主动退出），剩余在线 2 人",
        "[20:00:37.373] [INFO] 服务器已停止，断开 2 个客户端连接，线程池清空=是",
    ]), "服务器日志证据：多客户端、广播、重名、异常断线、主动退出、停服（对应图 4–图 10）")
    b.body("测试视频 docs/demo_video.mp4 是对真实窗口的自动重放，时长约 52 秒（416 帧），分辨率 1600×1200，"
           "8fps，H.264 编码，共 17 个阶段。视频依次展示：服务器启动、luo/luoo/luooo 登录、三人广播、"
           "私聊、重名登录失败、ghost 异常断线、luoo 主动退出（用户列表从 3 人变为 2 人）、服务器停止"
           "（客户端回到登录页并显示原因）、同端口重启后重新连接，以及 Git 提交历史。录制和编码工具"
           "见 tools/demo_main.cpp 与 tools/encode_main.cpp，脚本为 scripts/run_demo.bat。")
    b.body("由于报告文档不方便直接播放视频，视频文件单独提交到作业系统；报告中的图 1–图 10 就是该"
           "演示流程中同一套真实窗口的静态截图，可与视频内容相互对照。")


def build_summary_section(b):
    b.h1("实验总结")
    b.h2("1. 出错分析与解决")
    b.bullet("编译错误：第一次构建时 chatserver.cpp 报错“socket 使用未定义 class QTcpSocket”，"
             "原因是头文件里只有前向声明、没有包含 QTcpSocket 的完整定义。在 chatserver.cpp 加入 "
             "#include <QTcpSocket> 后通过；同时把忽略返回值且会触发 nodiscard 警告的 m_logFile.open() "
             "改成带 if 检查并记录 WARN 的写法。")
    b.bullet("线程退出与悬空指针：最初 stop() 在 waitForDone(3000) 返回后就直接 deleteLater 会话，"
             "如果工作线程的超时尚未结束，线程仍可能访问会话对象。修改为检查返回值，超时后记录 WARN "
             "并再次 waitForDone()，确认线程池清空后才删除会话；随后用停服/重启测试反复验证。")
    b.bullet("用户列表顺序：测试最初假设重登后用户顺序仍是原顺序，实际服务器按加入顺序维护列表，"
             "重登的客户端排到末尾。改为断言“用户集合一致且顺序等于加入顺序”，并在 12 个客户端并发登录时"
             "以服务器最终 users() 为基准比较每个客户端的列表快照，因为并发登录的先后本身不确定。")
    b.bullet("界面文字颜色：在深色系统主题下，用户列表和服务器统计行出现白字白底看不见的问题。"
             "在 QSS 和代码中显式给列表项、统计标签设置深色文字，截图确认可见。")
    b.bullet("界面简洁化：按任务书参考图重写客户端与服务器界面，去掉副标题、统计卡片、横幅和说明文字，"
             "客户端只保留顶部标题横幅、简洁登录卡片和消息区/用户列表/输入行，服务器页只保留控制行、"
             "日志与统计；用户列表中的自己由“（我）”改为“*”标记，并同步修改冒烟测试断言、重拍截图、"
             "重录演示视频和重新生成报告，避免文档与程序界面不一致。")
    b.bullet("自动化报告乱码：QtTest 的 -o 文件在 Windows 上默认按 GBK 写，中文在 UTF-8 工具中显示乱码。"
             "run_tests.bat 读取时按代码页 936 转成 UTF-8，再写入 docs/test_report.txt。")
    b.bullet("批处理文件：scripts\\*.bat 最初使用 LF 行尾和 UTF-8 中文，cmd 解析异常；统一改为 CRLF，"
             "并在开头 chcp 65001，解决中文输出和执行问题。")
    b.bullet("截图字体：ChatScreenshots 最初在 offscreen 平台运行，Qt 找不到字体目录，截图汉字全是方块。"
             "改为使用原生 windows 平台创建真实窗口并抓图，报告中的截图全部来自原生窗口。")
    b.bullet("视频编码：Qt 6.11 的 Multimedia 后端初始 canPushFrame 为 false，只有进入/结束锁定数据源"
             "后才刷新，导致录制工具认为不能推帧、sendVideoFrame 永远失败。通过录制后 pause()、处理事件、"
             "再 record() 触发状态刷新，最终全部帧发送成功，生成的 MP4 可播放。")
    b.h2("2. 代表性 AI 辅助开发过程")
    b.body("问题：Qt 的 QTcpServer 默认在主线程里为每个连接创建 QTcpSocket，如果直接用阻塞循环读取，"
           "界面会卡死；如果让主线程同时管理多个 socket 的发送，又容易出现线程归属混乱、广播时漏发或"
           "重发的问题。我需要一种“连接交给线程池、用户表只由一个线程修改、停服时能把原因发出去”的结构。")
    b.body("提示词：我向 AI 提出的需求如下。")
    b.code("请用 Qt 6 + CMake 实现一个多线程聊天室服务器：每个客户端连接交给 QThreadPool 管理，"
           "客户端可登录、广播、私聊；服务器界面不能阻塞；请说明每个对象属于哪个线程、跨线程用什么"
           "方式通信，并给出可测试的线程安全方案，特别是广播时不重复不遗漏、客户端异常断开和服务器"
           "停止时的处理。", "AI 提示词（原文）")
    b.body("AI 方案：重写 QTcpServer::incomingConnection(qintptr)，不创建主线程 socket，而是把原生"
           "描述符交给 QThreadPool 里的 QRunnable（ClientSession）；在 run() 所在线程里创建局部 "
           "QTcpSocket 并用阻塞等待读取，工作线程通过 Qt::QueuedConnection 把登录、消息、私聊、退出、"
           "断开事件发给主线程；主线程持有用户表和会话表并统一广播；每个会话用 QMutex 保护一个发送"
           "队列，用一个 std::atomic<bool> 停止标志和原因字符串；停服时先入队 shutdown，再请求停止，"
           "等待线程池结束后清理。")
    b.body("并发与运行验证：用 QtTest 构造 3 个、12 个原始 QTcpSocket 客户端验证广播数量、快速发送"
           "300 条消息、重名、异常 abort、非法 JSON、停服重启和同端口重连；用真实窗口验证登录、用户列表"
           "更新、私聊、重名提示、退出和停服提示；用 10ms 心跳计时器验证 GUI 事件循环在收发和断线时没有"
           "被阻塞。12 客户端测试观察到 active=12、max=32。")
    b.body("发现的问题：第一，AI 生成的 stop() 初版在 waitForDone(3000) 超时后直接删除会话，存在工作"
           "线程仍访问对象的竞态；第二，最初消息帧直接信任客户端传来的 sender，可能被伪造；第三，并发"
           "登录时用户列表到达顺序并不固定；第四，登录被拒绝或停服时如果立即关闭 socket，错误原因帧"
           "可能来不及写出。")
    b.body("自己的修改：把停服逻辑改为超时后再次等待全部线程退出再 deleteLater；服务器统一用自己的"
           "会话身份填写 sender、用服务器时间填写 time，广播时只构造一次帧再逐个入队；测试不再假设并发"
           "登录顺序，改为比较最终快照；会话退出前先把队列中的帧 flush 并等待字节写出，确保拒绝原因和"
           "停服通知能到达客户端；此外补充了菜单状态、内联错误提示和用户列表颜色等界面细节。")
    b.h2("3. 并发、线程安全与界面响应")
    b.body("本实验的线程归属和同步方式可以归纳为下表。核心原则是：共享数据只在主线程修改；工作线程"
           "只碰自己的局部 QTcpSocket；跨线程传递通过队列信号，共享队列用互斥量，停止标志用原子量。")
    b.table(
        ["对象/操作", "线程", "同步或通信方式", "说明"],
        [
            ["QTcpServer 监听与接入", "主线程", "重写 incomingConnection", "不在主线程创建 QTcpSocket"],
            ["ClientSession::run", "QThreadPool 工作线程", "局部 QTcpSocket 阻塞收发", "每连接一个会话任务"],
            ["发送帧队列", "主线程入队、工作线程取走", "QMutex + QQueue", "队列取出后释放锁再写出"],
            ["停止标志", "主线程/工作线程", "std::atomic<bool>", "requestStop 带原因，先写队列再停止"],
            ["loginRequested 等信号", "工作线程→主线程", "Qt::QueuedConnection", "不在工作线程改用户表"],
            ["用户表和广播", "仅主线程", "同一份 user list 快照", "保证各客户端列表一致"],
            ["客户端网络与界面", "客户端主线程", "非阻塞 QTcpSocket + 事件循环", "无 waitFor 调用，界面不阻塞"],
            ["服务器日志", "主线程", "追加写文件并 flush", "内存只保留最近 2000 条"],
        ],
        widths=[Cm(3.7), Cm(3.0), Cm(5.1), Cm(5.0)],
        caption="表 5　线程归属与同步方式")
    b.body("这里没有使用 QSemaphore，而是使用 QMutex + std::atomic + 队列信号：本实验需要保护的是“一个"
           "连接自己的发送队列和停止标志”，不需要限制某类资源的并发数量；真正的并发上限由 "
           "QThreadPool 的 32 个线程控制。互斥量保护临界区、原子量保证停止请求的可见性、Qt 的队列信号"
           "保证跨线程调用不直接触碰主线程对象，三者足以覆盖本实验的同步需求。若以后要限制例如“同时"
           "最多 10 个上传”或“数据库连接池 5 个”，再引入 QSemaphore 会更合适。")
    b.body("需要说明的并发限制是：线程池最多 32 个工作线程，超过上限的连接会先在池队列中等待。本实验"
           "课堂场景下 12 个客户端远小于该上限；若要支持更多客户端，可以改用异步事件驱动（每个 socket "
           "不独占线程）或增大线程池，但必须同时检查数据库、日志和广播等共享资源的同步。本实验的 3/12 "
           "客户端、300 条快速消息、主动退出、异常断开、停服重启、连接失败和协议异常测试覆盖了任务书"
           "要求的至少三类多客户端/异常场景，所有测试均通过，界面操作保持响应。")
    b.body("通过本实验，我掌握了 QTcpServer/QTcpSocket 的客户机/服务器模型、QThreadPool 与 QRunnable "
           "的用法、跨线程信号槽和队列通信、QMutex/原子量的基本线程同步，以及用 QtTest 对协议、并发、"
           "异常和界面做自动化验证的方法。同时体会到 AI 生成的代码不能直接照搬，必须通过日志、真实多"
           "客户端测试和并发/异常场景反复验证，尤其是线程退出、对象生命周期、发送队列和断开顺序这些"
           "“正常路径看不出问题、异常路径才暴露”的地方。")


def drop_unused_images(document):
    """删除不再被正文引用的图片关系，避免模板参考图仍残留在 docx 包内。"""
    used = set()
    for node in document.element.iter():
        for attr in (qn("r:embed"), qn("r:link"), qn("r:id")):
            value = node.get(attr)
            if value:
                used.add(value)
    for rId, rel in list(document.part.rels.items()):
        if rel.reltype == RT.IMAGE and rId not in used:
            document.part.drop_rel(rId)


def blacken_hyperlinks(document):
    """模板里的超链接没有显式颜色、会继承 Hyperlink 样式的蓝色，这里统一改为黑色。"""
    for hyperlink in document.element.body.iter(qn("w:hyperlink")):
        for run in hyperlink.iter(qn("w:r")):
            rpr = run.find(qn("w:rPr"))
            if rpr is None:
                rpr = OxmlElement("w:rPr")
                run.insert(0, rpr)
            color = rpr.find(qn("w:color"))
            if color is None:
                color = OxmlElement("w:color")
                rpr.append(color)
            color.set(qn("w:val"), "000000")
            for attr in ("w:themeColor", "w:themeShade", "w:themeTint"):
                if color.get(qn(attr)) is not None:
                    del color.attrib[qn(attr)]


# ---------------------------------------------------------------------------
# 主流程
# ---------------------------------------------------------------------------
def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--template",
                        default=os.path.join(WORKSPACE_DIR, "实验4-多线程程序设计_2026秋.docx"))
    parser.add_argument("--output",
                        default=os.path.join(WORKSPACE_DIR, "实验4-实验报告-罗彬-2024414290324.docx"))
    parser.add_argument("--shots", default=os.path.join(PROJECT_DIR, "docs", "screenshots"))
    args = parser.parse_args()

    if not os.path.exists(args.template):
        print("找不到模板：%s" % args.template)
        return 1

    document = docx.Document(args.template)
    table = document.tables[0]
    fix_cover(document)
    fill_header(table)

    body_cell = table.rows[4].cells[0]
    clear_body_cell(body_cell, keep=29)
    remove_reference_images(body_cell)
    update_environment(body_cell)
    builder = ReportBuilder(body_cell)

    build_steps(builder, args.shots)
    build_git_section(builder)
    build_test_section(builder)
    build_summary_section(builder)
    blacken_hyperlinks(document)
    drop_unused_images(document)

    document.save(args.output)
    print("已生成：%s" % args.output)
    return 0


if __name__ == "__main__":
    sys.exit(main())
