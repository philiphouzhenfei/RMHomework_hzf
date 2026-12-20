// armor_auto_test.cpp —— 装甲板检测算法自动测试工具
//
// 功能:
//   接收「算法 .cpp 文件」「待识别图像或视频」「输出路径」三个参数，自动完成:
//     1. 校验参数、输入文件、输出路径;
//     2. 生成测试外壳（重命名被测算法 main，调用其 preprocess / OutlineDraw / Pair）;
//     3. 调用 g++ + pkg-config opencv4 编译外壳（无需手工写 CMake / 复制代码）;
//     4. 图像输入: 输出带识别标注的结果图像;
//        视频输入: 逐帧识别，按原始帧率与分辨率写出结果视频
//        （优先用 ffmpeg 管道编码，如 libx264；ffmpeg 不可用时回退 OpenCV VideoWriter）;
//     5. 在控制台输出各阶段进度、耗时、统计信息、成功状态与错误信息。
//
// 编译:
//   g++ -O2 -std=c++17 armor_auto_test.cpp -o armor_auto_test
//   （本工具自身不链接 OpenCV，只需系统具备 g++、OpenCV 开发包 pkg-config opencv4；
//     可选安装 ffmpeg 以获得 H.264 编码输出）
//
// 用法:
//   ./armor_auto_test <算法.cpp> <输入图像或视频> <输出图像或视频> [选项]
// 选项:
//   -v, --verbose     输出被测算法自身的调试日志（灯条端点、装甲板信息等）
//   -k, --keep-temp   保留临时目录（生成的 harness.cpp、编译产物、compile.log）
//   -h, --help        显示帮助
//
// 退出码:
//   0 成功; 1 参数/校验错误; 2 编译错误; 3 运行或输出错误

#include <algorithm>
#include <chrono>
#include <cctype>
#include <cerrno>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#include <vector>

namespace fs = std::filesystem;
using namespace std;

// ============================================================================
// 测试外壳模板（编译时与算法 .cpp 合并）
// ============================================================================
static const char *kHarnessTemplate = R"CPP(// ===== 自动生成的测试外壳（由 armor_auto_test 生成） =====
#include <opencv2/videoio.hpp>
#include <opencv2/imgcodecs.hpp>
#include <opencv2/imgproc.hpp>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <csignal>
#include <cstdio>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>
#include <sys/wait.h>
#include <unistd.h>
#include <vector>

// 重命名被测算法中的 main，避免与外壳 main 冲突；算法源文件保持原样
#define main algorithm_main
#include "@@ALGO_CPP@@"
#undef main

using namespace cv;
using namespace std;

struct FrameResult
{
    int bars;
    int armors;
};

static string lowerStr(string s)
{
    for (char &c : s)
    {
        c = (char)tolower((unsigned char)c);
    }
    return s;
}

static string fileExt(const string &p)
{
    size_t slash = p.find_last_of("/\\");
    size_t dot = p.find_last_of('.');
    if (dot == string::npos || (slash != string::npos && dot < slash))
    {
        return "";
    }
    return lowerStr(p.substr(dot));
}

static long long fileBytes(const string &p)
{
    ifstream ifs(p, ios::binary | ios::ate);
    if (!ifs)
    {
        return -1;
    }
    return (long long)ifs.tellg();
}

static string shq(const string &s)
{
    string r = "'";
    for (char c : s)
    {
        if (c == '\'')
        {
            r += "'\\''";
        }
        else
        {
            r += c;
        }
    }
    r += "'";
    return r;
}

// 执行命令并读取其标准输出（stderr 丢弃）
static string popenCapture(const string &cmd, int *exitCode)
{
    string out;
    FILE *fp = popen(cmd.c_str(), "r");
    if (!fp)
    {
        if (exitCode)
        {
            *exitCode = -1;
        }
        return out;
    }
    char buf[4096];
    while (fgets(buf, sizeof(buf), fp))
    {
        out += buf;
    }
    int st = pclose(fp);
    if (exitCode)
    {
        *exitCode = (st != -1 && WIFEXITED(st)) ? WEXITSTATUS(st) : -1;
    }
    return out;
}

static bool ffmpegAvailable()
{
    int st = -1;
    popenCapture("ffmpeg -version 2>/dev/null", &st);
    return st == 0;
}

static bool ffmpegHasEncoder(const string &encoders, const string &name)
{
    return encoders.find(" " + name + " ") != string::npos;
}

// 构造 ffmpeg 原始帧管道编码命令；无法选择编码器时返回空串
static string buildFfmpegCmd(const string &output, Size sz, double fps, string &desc)
{
    static string encoders = popenCapture("ffmpeg -hide_banner -encoders 2>/dev/null", nullptr);
    string ext = fileExt(output);
    string enc, extra;
    if (ext == ".webm")
    {
        if (ffmpegHasEncoder(encoders, "libvpx-vp9"))
        {
            enc = "libvpx-vp9";
            extra = "-b:v 0 -crf 32";
        }
    }
    else
    {
        if (ffmpegHasEncoder(encoders, "libx264"))
        {
            enc = "libx264";
            extra = "-preset veryfast -crf 20";
        }
        else if (ffmpegHasEncoder(encoders, "mpeg4"))
        {
            enc = "mpeg4";
            extra = "-q:v 3";
        }
    }
    if (enc.empty())
    {
        return "";
    }
    string pix = (sz.width % 2 == 0 && sz.height % 2 == 0) ? "yuv420p" : "yuv444p";
    ostringstream os;
    os << "ffmpeg -y -hide_banner -loglevel error -f rawvideo -pix_fmt bgr24"
       << " -video_size " << sz.width << "x" << sz.height
       << " -framerate " << fixed << setprecision(6) << fps
       << " -i - -an -c:v " << enc << " " << extra << " -pix_fmt " << pix;
    if (ext == ".mp4" || ext == ".mov" || ext == ".m4v")
    {
        os << " -movflags +faststart";
    }
    os << " " << shq(output);
    desc = enc;
    return os.str();
}

// 预检：把首帧交给 ffmpeg 完整编码并正常收尾，确认编码器/容器/参数确实可用
static bool preflightFfmpeg(const string &cmd, const Mat &frame)
{
    if (!frame.isContinuous())
    {
        return false;
    }
    FILE *pp = popen(cmd.c_str(), "w");
    if (!pp)
    {
        return false;
    }
    size_t bytes = frame.total() * frame.elemSize();
    size_t wr = fwrite(frame.data, 1, bytes, pp);
    int st = pclose(pp);
    return wr == bytes && st != -1 && WIFEXITED(st) && WEXITSTATUS(st) == 0;
}

// 与算法 main 相同的识别流程: 蓝/红分别预处理 -> 绘制灯条端点 -> 配对装甲板
// 输入 frame 为原始帧，输出 frame 为叠加识别标注的帧
static void detectFrame(Mat &frame, FrameResult &res, bool verbose)
{
    Mat imgB = frame.clone(), imgR = frame.clone(), img1 = frame.clone();
    Mat pre0, pre1, pre;
    preprocess(imgB, pre0, 0); // 蓝色灯条掩码
    preprocess(imgR, pre1, 1); // 红色灯条掩码
    cv::add(pre0, pre1, pre);

    // 捕获算法自身的调试输出（灯条端点日志 + Pair 的装甲板日志），
    // 按 "[Armor] id=" 行统计本帧装甲板数量
    ostringstream cap;
    streambuf *old = cout.rdbuf(cap.rdbuf());
    vector<LightBar> bars;
    OutlineDraw(img1, pre0, 0, bars);
    OutlineDraw(img1, pre1, 1, bars);
    Pair(img1, bars);
    cout.rdbuf(old);
    res.bars = (int)bars.size();

    string log = cap.str();
    if (verbose && !log.empty())
    {
        cout << log;
    }
    int cnt = 0;
    istringstream iss(log);
    string line;
    while (getline(iss, line))
    {
        if (line.rfind("[Armor] id=", 0) == 0)
        {
            cnt++;
        }
    }
    res.armors = cnt;
    frame = img1; // 共享标注后的图像数据
}

static int runImage(const string &input, const string &output, bool verbose)
{
    Mat img = imread(input, IMREAD_COLOR);
    if (img.empty())
    {
        cerr << "[错误] 无法读取输入图像（文件损坏或不是 OpenCV 支持的图像格式）: " << input << endl;
        return 3;
    }

    FrameResult r = {0, 0};
    auto t0 = chrono::steady_clock::now();
    detectFrame(img, r, verbose);
    double ms = chrono::duration<double, milli>(chrono::steady_clock::now() - t0).count();

    if (!imwrite(output, img))
    {
        cerr << "[错误] 写出结果图像失败（请检查输出路径、目录权限及扩展名）: " << output << endl;
        return 3;
    }

    cout << "[完成] 图像 " << img.cols << "x" << img.rows
         << " | 灯条 " << r.bars << " | 装甲板 " << r.armors
         << " | 识别耗时 " << fixed << setprecision(1) << ms << " ms" << endl;
    cout << "[成功] 识别结果已保存: " << output << " (" << fileBytes(output) << " 字节)" << endl;
    return 0;
}

static int runVideo(const string &input, const string &output, bool verbose)
{
    VideoCapture cap(input);
    if (!cap.isOpened())
    {
        cerr << "[错误] 无法打开输入视频: " << input << endl;
        return 3;
    }

    // 保留原始帧率；无法读取时回退 30 fps 并提示
    double srcFps = cap.get(CAP_PROP_FPS);
    if (!(srcFps > 0.0) || srcFps > 1000.0 || std::isnan(srcFps))
    {
        cout << "[提示] 无法读取有效帧率(" << srcFps << ")，回退为 30 fps" << endl;
        srcFps = 30.0;
    }
    double frameCntD = cap.get(CAP_PROP_FRAME_COUNT);
    long long total = (frameCntD > 0.5 && frameCntD < 1e9) ? (long long)llround(frameCntD) : 0;

    const bool haveFfmpeg = ffmpegAvailable();
    const int FOURCC_MJPG = VideoWriter::fourcc('M', 'J', 'P', 'G');

    enum OutKind
    {
        OUT_NONE,
        OUT_FFMPEG,
        OUT_CV
    };
    OutKind outKind = OUT_NONE;
    FILE *outPipe = nullptr;
    VideoWriter writer;
    bool writerReady = false;
    bool ffWriteFailed = false;
    Size outSize;
    bool sizeWarned = false;

    long long frames = 0, armorFrames = 0, armorTotal = 0, barTotal = 0;
    auto t0 = chrono::steady_clock::now();
    const bool tty = (isatty(STDOUT_FILENO) != 0);
    long long step = (total > 0) ? max(1LL, total / 20) : 25; // 约每 5% 汇报一次
    long long nextReport = 1;

    Mat frame;
    while (true)
    {
        if (!cap.read(frame) || frame.empty())
        {
            break;
        }
        // 保留原始分辨率；若个别帧尺寸与首帧不同则按首帧尺寸缩放后写入
        if (writerReady && frame.size() != outSize)
        {
            if (!sizeWarned)
            {
                cout << "\n[提示] 检测到帧尺寸与首帧不一致，已按首帧尺寸 " << outSize.width << "x" << outSize.height << " 缩放" << endl;
                sizeWarned = true;
            }
            resize(frame, frame, outSize);
        }

        FrameResult r = {0, 0};
        detectFrame(frame, r, verbose);
        frames++;
        barTotal += r.bars;
        armorTotal += r.armors;
        if (r.armors > 0)
        {
            armorFrames++;
        }

        // 首帧确定输出分辨率与帧率，并完成输出器初始化
        if (!writerReady)
        {
            outSize = frame.size();
            string encDesc;
            string ffCmd = haveFfmpeg ? buildFfmpegCmd(output, outSize, srcFps, encDesc) : "";
            if (!ffCmd.empty() && preflightFfmpeg(ffCmd, frame))
            {
                outPipe = popen(ffCmd.c_str(), "w");
                if (outPipe)
                {
                    outKind = OUT_FFMPEG;
                    cout << "[信息] 视频编码: ffmpeg/" << encDesc
                         << " | 原始帧率 " << fixed << setprecision(3) << srcFps
                         << " fps | 原始分辨率 " << outSize.width << "x" << outSize.height << endl;
                }
            }
            if (!outPipe)
            {
                if (haveFfmpeg && !ffCmd.empty())
                {
                    cout << "[提示] ffmpeg 管道编码不可用，回退为 OpenCV VideoWriter" << endl;
                }
                // 按输出扩展名选择编码器（.avi 用 MJPG，其余用 mp4v），失败时回退 MJPG
                int fourcc = (fileExt(output) == ".avi") ? FOURCC_MJPG : VideoWriter::fourcc('m', 'p', '4', 'v');
                writer.open(output, fourcc, srcFps, outSize, true);
                if (!writer.isOpened())
                {
                    if (fourcc != FOURCC_MJPG)
                    {
                        writer.open(output, FOURCC_MJPG, srcFps, outSize, true);
                        if (writer.isOpened())
                        {
                            cout << "[提示] 默认编码器不可用，已回退为 MJPG 编码" << endl;
                        }
                    }
                    if (!writer.isOpened())
                    {
                        cerr << "\n[错误] 无法创建输出视频（编码器不可用或输出路径不可写）: " << output << endl;
                        return 3;
                    }
                }
                outKind = OUT_CV;
            }
            writerReady = true;
        }

        // 写入标注后的帧
        if (outKind == OUT_FFMPEG)
        {
            if (!frame.isContinuous())
            {
                frame = frame.clone();
            }
            size_t bytes = frame.total() * frame.elemSize();
            if (fwrite(frame.data, 1, bytes, outPipe) != bytes)
            {
                ffWriteFailed = true;
                break;
            }
        }
        else
        {
            writer.write(frame);
        }

        // 进度输出
        if (frames == 1 || frames >= nextReport || (total > 0 && frames == total))
        {
            double el = chrono::duration<double>(chrono::steady_clock::now() - t0).count();
            ostringstream line;
            line << "[进度] 帧 " << frames;
            if (total > 0)
            {
                double pct = min(100.0, 100.0 * (double)frames / (double)total);
                line << "/" << total << " (" << fixed << setprecision(1) << pct << "%)";
            }
            line << " | 检出装甲板 " << armorFrames << " 帧 | 已用时 " << fixed << setprecision(1) << el << " s";
            if (tty)
            {
                cout << "\r" << line.str() << string(8, ' ') << flush;
            }
            else
            {
                cout << line.str() << endl;
            }
            nextReport = frames + step;
        }
    }

    // 收尾输出器并检查状态
    int ffStatus = 0;
    if (outKind == OUT_FFMPEG && outPipe)
    {
        int st = pclose(outPipe);
        outPipe = nullptr;
        ffStatus = (st != -1 && WIFEXITED(st)) ? WEXITSTATUS(st) : -1;
    }
    else if (outKind == OUT_CV)
    {
        writer.release();
    }
    cap.release();

    if (frames == 0)
    {
        cerr << "[错误] 输入视频中没有可读取的帧: " << input << endl;
        return 3;
    }
    if (ffWriteFailed || (outKind == OUT_FFMPEG && ffStatus != 0))
    {
        cerr << "\n[错误] ffmpeg 编码过程失败（退出码 " << ffStatus << "），输出视频不完整: " << output << endl;
        return 3;
    }

    double el = chrono::duration<double>(chrono::steady_clock::now() - t0).count();
    if (tty)
    {
        cout << endl;
    }
    long long bytes = fileBytes(output);
    if (bytes <= 0)
    {
        cerr << "[错误] 输出视频文件为空或不存在: " << output << endl;
        return 3;
    }

    cout << "[完成] 视频 " << outSize.width << "x" << outSize.height
         << " @ " << fixed << setprecision(3) << srcFps << " fps"
         << " | 处理帧数 " << frames
         << " | 检出装甲板 " << armorFrames << " 帧（共 " << armorTotal << " 个）"
         << " | 灯条累计 " << barTotal
         << " | 总耗时 " << fixed << setprecision(1) << el << " s" << endl;
    cout << "[成功] 识别结果视频已保存: " << output << " (" << bytes << " 字节)" << endl;
    return 0;
}

int main(int argc, char **argv)
{
    signal(SIGPIPE, SIG_IGN); // ffmpeg 提前退出时避免 fwrite 触发 SIGPIPE 终止进程

    if (argc < 4)
    {
        cerr << "[错误] 测试外壳参数不足" << endl;
        return 2;
    }
    string input = argv[1];
    string output = argv[2];
    string mode = argv[3];
    bool verbose = (argc > 4 && string(argv[4]) == "1");

    if (mode == "image")
    {
        return runImage(input, output, verbose);
    }
    if (mode == "video")
    {
        return runVideo(input, output, verbose);
    }
    cerr << "[错误] 未知处理模式: " << mode << endl;
    return 2;
}
)CPP";

// ============================================================================
// 工具函数
// ============================================================================
static string lowerStr(string s)
{
    for (char &c : s)
    {
        c = (char)tolower((unsigned char)c);
    }
    return s;
}

static string extLower(const fs::path &p)
{
    return lowerStr(p.extension().string());
}

static vector<string> imageExts()
{
    return {".png", ".jpg", ".jpeg", ".bmp", ".tif", ".tiff", ".webp", ".ppm", ".pgm", ".pbm", ".jp2", ".dib"};
}

static vector<string> videoExts()
{
    return {".mp4", ".avi", ".mkv", ".mov", ".m4v", ".wmv", ".mpg", ".mpeg", ".webm", ".ts", ".3gp", ".flv"};
}

static bool contains(const vector<string> &v, const string &x)
{
    return find(v.begin(), v.end(), x) != v.end();
}

// 单引号安全转义，供 /bin/sh 命令使用
static string shq(const string &s)
{
    string r = "'";
    for (char c : s)
    {
        if (c == '\'')
        {
            r += "'\\''";
        }
        else
        {
            r += c;
        }
    }
    r += "'";
    return r;
}

// 生成 C/C++ 头文件路径字面量转义
static string cppEscape(const string &s)
{
    string r;
    for (char c : s)
    {
        if (c == '\\' || c == '"')
        {
            r += '\\';
        }
        r += c;
    }
    return r;
}

static string trim(string s)
{
    size_t b = s.find_first_not_of(" \t\r\n");
    if (b == string::npos)
    {
        return "";
    }
    size_t e = s.find_last_not_of(" \t\r\n");
    return s.substr(b, e - b + 1);
}

static string humanBytes(long long n)
{
    if (n < 0)
    {
        return "未知";
    }
    ostringstream os;
    if (n < 1024)
    {
        os << n << " 字节";
    }
    else if (n < 1024LL * 1024)
    {
        os << fixed << setprecision(1) << (double)n / 1024.0 << " KB";
    }
    else if (n < 1024LL * 1024 * 1024)
    {
        os << fixed << setprecision(2) << (double)n / (1024.0 * 1024.0) << " MB";
    }
    else
    {
        os << fixed << setprecision(2) << (double)n / (1024.0 * 1024.0 * 1024.0) << " GB";
    }
    return os.str();
}

// 执行命令并捕获标准输出（stderr 丢弃），返回输出；退出码写入 exitCode
static string runCapture(const string &cmd, int *exitCode)
{
    string out;
    FILE *fp = popen(cmd.c_str(), "r");
    if (!fp)
    {
        if (exitCode)
        {
            *exitCode = -1;
        }
        return out;
    }
    char buf[4096];
    while (fgets(buf, sizeof(buf), fp))
    {
        out += buf;
    }
    int st = pclose(fp);
    if (exitCode)
    {
        *exitCode = (st != -1 && WIFEXITED(st)) ? WEXITSTATUS(st) : -1;
    }
    return out;
}

static string readTextFile(const fs::path &p)
{
    ifstream ifs(p);
    ostringstream os;
    os << ifs.rdbuf();
    return os.str();
}

// 临时目录 RAII：退出时自动清理（--keep-temp 时保留）
struct TempDir
{
    fs::path path;
    bool keep = false;
    ~TempDir()
    {
        if (!keep && !path.empty())
        {
            error_code ec;
            fs::remove_all(path, ec);
        }
    }
};

static void printUsage(const char *prog)
{
    cout << "用法: " << prog << " <算法.cpp> <输入图像或视频> <输出图像或视频> [选项]\n"
         << "\n"
         << "参数:\n"
         << "  算法.cpp            被测装甲板检测算法源文件（需包含 preprocess / OutlineDraw / Pair）\n"
         << "  输入图像或视频      待识别的图像（png/jpg/...）或视频（mp4/avi/...）\n"
         << "  输出图像或视频      图像输入 -> 标注后的图像；视频输入 -> 逐帧处理后的视频\n"
         << "                      视频输出保留原始帧率与分辨率（推荐 .mp4，有 ffmpeg 时用 libx264 编码）\n"
         << "选项:\n"
         << "  -v, --verbose       在控制台输出算法自身的调试日志\n"
         << "  -k, --keep-temp     保留临时目录（生成的 harness.cpp、runner、compile.log）\n"
         << "  -h, --help          显示本帮助\n"
         << "\n"
         << "示例:\n"
         << "  " << prog << " src/armor_detector.cpp imgs/red_straight_ahead.png out/vis.png\n"
         << "  " << prog << " src/armor_detector.cpp videos/armor.avi out/result.mp4\n"
         << "  " << prog << " -v src/armor_detector.cpp frame_2450.png out/vis.png\n";
}

static int fail(const string &msg, int code = 1)
{
    cerr << "[错误] " << msg << endl;
    return code;
}

// ============================================================================
// 主流程
// ============================================================================
int main(int argc, char **argv)
{
    auto tStart = chrono::steady_clock::now();

    // ---------- 参数解析 ----------
    vector<string> positional;
    bool verbose = false;
    bool keepTemp = false;
    bool endOfOpts = false;
    for (int i = 1; i < argc; i++)
    {
        string a = argv[i];
        if (!endOfOpts && a == "--")
        {
            endOfOpts = true;
        }
        else if (!endOfOpts && (a == "-h" || a == "--help"))
        {
            printUsage(argv[0]);
            return 0;
        }
        else if (!endOfOpts && (a == "-v" || a == "--verbose"))
        {
            verbose = true;
        }
        else if (!endOfOpts && (a == "-k" || a == "--keep-temp"))
        {
            keepTemp = true;
        }
        else if (!endOfOpts && a.size() > 1 && a[0] == '-')
        {
            cerr << "[错误] 未知选项: " << a << endl;
            printUsage(argv[0]);
            return 1;
        }
        else
        {
            positional.push_back(a);
        }
    }
    if (positional.size() != 3)
    {
        cerr << "[错误] 参数数量不正确：需要 3 个位置参数（算法.cpp、输入文件、输出路径），实际 "
             << positional.size() << " 个" << endl;
        printUsage(argv[0]);
        return 1;
    }

    const string algoArg = positional[0];
    const string inArg = positional[1];
    const string outArg = positional[2];

    cout << "==== 装甲板检测算法自动测试工具 ====" << endl;
    cout << "[1/5] 校验参数与输入文件..." << endl;

    // ---------- 校验算法文件 ----------
    fs::path algoPath = fs::absolute(algoArg);
    error_code ec;
    if (!fs::exists(algoPath, ec) || ec)
    {
        return fail("算法文件不存在: " + algoPath.string());
    }
    if (!fs::is_regular_file(algoPath, ec) || ec)
    {
        return fail("算法路径不是普通文件: " + algoPath.string());
    }
    string algoExt = extLower(algoPath);
    if (algoExt != ".cpp" && algoExt != ".cc" && algoExt != ".cxx")
    {
        cout << "[提示] 算法文件扩展名为 " << (algoExt.empty() ? "(无)" : algoExt)
             << "，将按 C++ 源文件尝试编译" << endl;
    }
    {
        ifstream ifs(algoPath);
        if (!ifs)
        {
            return fail("算法文件无法读取（权限不足?）: " + algoPath.string());
        }
        ifs.seekg(0, ios::end);
        if (ifs.tellg() <= 0)
        {
            return fail("算法文件为空: " + algoPath.string());
        }
    }
    algoPath = fs::canonical(algoPath, ec);

    // ---------- 校验输入文件 ----------
    fs::path inPath = fs::absolute(inArg);
    if (!fs::exists(inPath, ec) || ec)
    {
        return fail("输入文件不存在: " + inPath.string());
    }
    if (!fs::is_regular_file(inPath, ec) || ec)
    {
        return fail("输入路径不是普通文件（不支持目录或设备作为输入）: " + inPath.string());
    }
    {
        ifstream ifs(inPath, ios::binary);
        if (!ifs)
        {
            return fail("输入文件无法读取（权限不足?）: " + inPath.string());
        }
        ifs.seekg(0, ios::end);
        if (ifs.tellg() <= 0)
        {
            return fail("输入文件为空: " + inPath.string());
        }
    }
    uintmax_t inBytes = fs::file_size(inPath, ec);
    inPath = fs::canonical(inPath, ec);

    // 输入类型：按扩展名判断；未知扩展名时结合输出扩展名推断，由外壳实际读取后再报错
    const vector<string> imgExts = imageExts();
    const vector<string> vidExts = videoExts();
    string inExt = extLower(inPath);
    enum Kind
    {
        K_IMAGE,
        K_VIDEO,
        K_UNKNOWN
    };
    Kind inKind = contains(imgExts, inExt) ? K_IMAGE : (contains(vidExts, inExt) ? K_VIDEO : K_UNKNOWN);

    // ---------- 校验输出路径 ----------
    if (outArg.empty() || outArg.back() == '/')
    {
        return fail("输出路径必须是文件路径，不能是目录: " + outArg);
    }
    fs::path outPath = fs::absolute(outArg).lexically_normal();
    if (outPath.filename().empty() || outPath.filename() == "." || outPath.filename() == "..")
    {
        return fail("输出路径必须是文件路径，不能是目录: " + outPath.string());
    }
    if (fs::exists(outPath, ec) && fs::is_directory(outPath, ec))
    {
        return fail("输出路径是一个已存在的目录，请指定输出文件路径: " + outPath.string());
    }
    string outExt = extLower(outPath);
    if (outExt.empty())
    {
        return fail("输出路径缺少扩展名，无法确定输出格式（图像如 .png/.jpg，视频如 .mp4/.avi）: " + outPath.string());
    }
    bool outIsImage = contains(imgExts, outExt);
    bool outIsVideo = contains(vidExts, outExt);
    if (!outIsImage && !outIsVideo)
    {
        return fail("不支持的输出扩展名: " + outExt +
                    "\n        支持的图像格式: .png .jpg .jpeg .bmp .tif .tiff .webp .ppm .pgm .pbm ..."
                    "\n        支持的视频格式: .mp4 .avi .mkv .mov .m4v .wmv .mpg .mpeg .webm ...");
    }

    // 输入类型与输出类型一致性 + 处理模式
    string mode;
    if (inKind == K_IMAGE)
    {
        if (outIsVideo)
        {
            return fail("输入是图像（" + inExt + "），输出却使用了视频扩展名 " + outExt +
                        "；图像输入应输出图像（如 .png/.jpg）");
        }
        mode = "image";
    }
    else if (inKind == K_VIDEO)
    {
        if (outIsImage)
        {
            return fail("输入是视频（" + inExt + "），输出却使用了图像扩展名 " + outExt +
                        "；视频输入应输出视频（如 .mp4/.avi）");
        }
        mode = "video";
    }
    else
    {
        // 未知输入扩展名：以输出扩展名决定预期类型，由外壳实际读取后再校验
        mode = outIsVideo ? "video" : "image";
        cout << "[提示] 输入扩展名 " << (inExt.empty() ? "(无)" : inExt)
             << " 未识别，将按输出扩展名推断为" << (outIsVideo ? "视频" : "图像") << "并探测读取" << endl;
    }

    // 输出目录必须存在且可写
    fs::path outDir = outPath.parent_path();
    if (outDir.empty())
    {
        outDir = fs::current_path();
    }
    if (!fs::exists(outDir, ec) || !fs::is_directory(outDir, ec))
    {
        return fail("输出目录不存在: " + outDir.string() + "（请先创建该目录）");
    }
    if (access(outDir.c_str(), W_OK) != 0)
    {
        return fail("输出目录不可写: " + outDir.string());
    }

    // 输出不能覆盖输入文件
    if (fs::exists(outPath, ec))
    {
        error_code ec2;
        bool same = false;
        if (fs::equivalent(outPath, inPath, ec2) && !ec2)
        {
            same = true;
        }
        else
        {
            same = fs::weakly_canonical(outPath, ec2).string() == inPath.string();
        }
        if (same)
        {
            return fail("输出路径与输入文件相同，会覆盖原始输入: " + outPath.string());
        }
        if (!fs::is_regular_file(outPath, ec))
        {
            return fail("输出路径已存在且不是普通文件: " + outPath.string());
        }
        if (access(outPath.c_str(), W_OK) != 0)
        {
            return fail("已存在的输出文件不可写: " + outPath.string());
        }
        cout << "[提示] 输出文件已存在，将被覆盖: " << outPath.string() << endl;
    }

    cout << "      算法: " << algoPath.string() << " (" << humanBytes((long long)fs::file_size(algoPath, ec)) << ")" << endl;
    cout << "      输入: " << inPath.string() << " (" << humanBytes((long long)inBytes) << ", "
         << (mode == "video" ? "视频" : "图像") << ")" << endl;
    cout << "      输出: " << outPath.string() << " (" << (mode == "video" ? "视频 → 逐帧识别合成" : "图像 → 标注结果") << ")" << endl;

    // ---------- 生成测试外壳 ----------
    cout << "[2/5] 生成测试外壳..." << endl;
    TempDir tmp;
    tmp.keep = keepTemp;
    const string ts = to_string((long long)chrono::duration_cast<chrono::milliseconds>(
                                    chrono::system_clock::now().time_since_epoch())
                                    .count());
    tmp.path = fs::temp_directory_path() / ("armor_auto_test_" + to_string((long long)getpid()) + "_" + ts);
    ec.clear();
    fs::create_directories(tmp.path, ec);
    if (ec || !fs::exists(tmp.path))
    {
        return fail("无法创建临时目录 " + tmp.path.string() + ": " + ec.message());
    }

    string harnessSrc = kHarnessTemplate;
    const string token = "@@ALGO_CPP@@";
    size_t tokenPos = harnessSrc.find(token);
    if (tokenPos == string::npos)
    {
        return fail("内部错误：外壳模板缺少算法路径占位符");
    }
    harnessSrc.replace(tokenPos, token.size(), cppEscape(algoPath.string()));

    fs::path harnessPath = tmp.path / "harness.cpp";
    {
        ofstream ofs(harnessPath);
        if (!ofs)
        {
            return fail("无法写入测试外壳: " + harnessPath.string());
        }
        ofs << harnessSrc;
        if (!ofs.good())
        {
            return fail("写入测试外壳失败（磁盘空间不足?）: " + harnessPath.string());
        }
    }
    cout << "      临时目录: " << tmp.path.string() << endl;

    // ---------- 获取 OpenCV 编译参数并编译 ----------
    cout << "[3/5] 编译算法与测试外壳..." << endl;
    string cvFlags;
    int pcSt = -1;
    for (const char *pkg : {"opencv4", "opencv"})
    {
        string cmd = string("pkg-config --cflags --libs ") + pkg + " 2>/dev/null";
        string out = runCapture(cmd, &pcSt);
        if (pcSt == 0 && !trim(out).empty())
        {
            cvFlags = trim(out);
            break;
        }
    }
    if (pcSt != 0 || cvFlags.empty())
    {
        return fail("未找到 OpenCV 开发包（pkg-config opencv4 / opencv 均失败）。\n"
                    "        请先安装 OpenCV 开发包（如 sudo apt install libopencv-dev），"
                    "并确认 `pkg-config --modversion opencv4` 可正常输出版本号。",
                    2);
    }

    fs::path compileLog = tmp.path / "compile.log";
    fs::path runnerPath = tmp.path / "runner";
    string compileCmd = "cd " + shq(tmp.path.string()) +
                        " && g++ -O2 -std=c++17 harness.cpp -o runner " + cvFlags +
                        " > compile.log 2>&1";
    auto tc0 = chrono::steady_clock::now();
    int compileRaw = system(compileCmd.c_str());
    double compileSec = chrono::duration<double>(chrono::steady_clock::now() - tc0).count();
    int compileCode = (compileRaw == -1) ? -1 : (WIFEXITED(compileRaw) ? WEXITSTATUS(compileRaw) : -1);
    if (compileCode != 0 || !fs::exists(runnerPath))
    {
        cerr << "[错误] 编译失败（退出码 " << compileCode << "）";
        if (compileCode == 127)
        {
            cerr << "：未找到 g++ 编译器，请安装 g++";
        }
        cerr << endl;
        string log = readTextFile(compileLog);
        if (!log.empty())
        {
            cerr << "-------- 编译器输出 (compile.log) --------" << endl
                 << log;
            if (log.back() != '\n')
            {
                cerr << endl;
            }
            cerr << "------------------------------------------" << endl;
        }
        else
        {
            cerr << "（未产生编译日志，请检查 g++ 是否正确安装）" << endl;
        }
        cerr << "[提示] 请确认算法文件实现了外壳调用的 preprocess / OutlineDraw / Pair 及 LightBar 结构；"
                "临时文件保留在: " << tmp.path.string() << endl;
        tmp.keep = true; // 编译失败时保留现场便于排查
        return 2;
    }
    cout << "      编译成功，耗时 " << fixed << setprecision(2) << compileSec << " s" << endl;

    // ---------- 运行识别 ----------
    cout << "[4/5] 运行算法进行识别..." << endl;
    cout.unsetf(ios::fixed);
    string runCmd = "cd " + shq(tmp.path.string()) + " && ./runner " +
                    shq(inPath.string()) + " " + shq(outPath.string()) + " " + mode + " " +
                    (verbose ? "1" : "0");
    int runRaw = system(runCmd.c_str());
    int runCode = (runRaw == -1) ? -1 : (WIFEXITED(runRaw) ? WEXITSTATUS(runRaw) : -1);
    if (runCode != 0)
    {
        if (runCode == -1)
        {
            cerr << "[错误] 启动识别进程失败" << endl;
        }
        else if (WIFSIGNALED(runRaw))
        {
            cerr << "[错误] 识别进程被信号 " << WTERMSIG(runRaw) << " 终止" << endl;
        }
        else
        {
            cerr << "[错误] 识别过程失败（退出码 " << runCode << "）" << endl;
        }
        cerr << "[提示] 临时目录保留在: " << tmp.path.string() << endl;
        tmp.keep = true;
        return 3;
    }

    // ---------- 校验输出 ----------
    cout << "[5/5] 检查输出结果..." << endl;
    ec.clear();
    if (!fs::exists(outPath, ec) || !fs::is_regular_file(outPath, ec))
    {
        return fail("识别进程已结束，但未找到输出文件: " + outPath.string(), 3);
    }
    uintmax_t outBytes = fs::file_size(outPath, ec);
    if (ec || outBytes == 0)
    {
        return fail("输出文件为空: " + outPath.string(), 3);
    }

    double totalSec = chrono::duration<double>(chrono::steady_clock::now() - tStart).count();
    cout << "----------------------------------------" << endl;
    cout << "[成功] 自动测试完成！" << endl;
    cout << "        算法文件: " << algoPath.string() << endl;
    cout << "        输入文件: " << inPath.string() << endl;
    cout << "        输出文件: " << outPath.string() << " (" << humanBytes((long long)outBytes) << ")" << endl;
    cout << "        总耗时: " << fixed << setprecision(2) << totalSec << " s"
         << "（编译 " << compileSec << " s）" << endl;
    if (keepTemp)
    {
        cout << "        临时目录已保留: " << tmp.path.string() << endl;
    }
    return 0;
}
