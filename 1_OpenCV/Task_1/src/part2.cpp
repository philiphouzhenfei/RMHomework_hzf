//这是ai版

// ============================================================================
// Part 2: 寻找图形外轮廓并计算面积
//   1. 提取 shapes.png 中所有几何图形的外轮廓并计算面积
//   2. 交互式滑动条动态过滤面积范围，在筛选出的图形旁标注面积数值
//   3. 按 q 退出，最终结果保存到 output/part2_contour_area.png
//
// 无图形环境（服务器/容器）自动降级为无交互模式：可用命令行参数指定
// 面积区间，直接渲染并保存结果。详细解析见 README.md。
// ============================================================================
#include <opencv2/core.hpp>
#include <opencv2/imgproc.hpp>
#include <opencv2/imgcodecs.hpp>
#include <opencv2/highgui.hpp>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

// ---- 公共小工具（内联实现，本文件可独立编译，不依赖外部头文件）----
namespace task {
namespace fs = std::filesystem;

// 题目根目录：优先使用命令行传入的目录，否则使用 CMake 注入的 TASK_DIR。
inline fs::path baseDir(const std::string& override_path = "") {
  if (!override_path.empty()) return fs::path(override_path);
#ifdef TASK_DIR
  return fs::path(TASK_DIR);
#else
  return fs::current_path();
#endif
}

// 保存图像前自动创建父目录，失败时给出明确报错。
inline bool saveImage(const fs::path& path, const cv::Mat& img) {
  std::error_code ec;
  fs::create_directories(path.parent_path(), ec);
  const bool ok = cv::imwrite(path.string(), img);
  if (!ok) std::cerr << "[错误] 写入失败: " << path << "\n";
  return ok;
}

// 当前环境是否具备 GUI 显示条件（无 DISPLAY 的服务器/容器视为无 GUI）。
inline bool hasDisplay() {
  const char* disp = std::getenv("DISPLAY");
  return disp != nullptr && disp[0] != '\0';
}
}  // namespace task

namespace {

struct Shape {
  std::vector<cv::Point> contour;
  double area = 0.0;
  cv::Point centroid;
  std::string name;
};

// 用多边形逼近的顶点数 + 圆度给图形分类（用于标注，面积才是本题核心）
std::string classifyShape(const std::vector<cv::Point>& contour) {
  const double peri = cv::arcLength(contour, true);
  std::vector<cv::Point> approx;
  cv::approxPolyDP(contour, approx, 0.02 * peri, true);
  const size_t n = approx.size();
  if (n == 3) return "triangle";
  if (n == 4) {
    const cv::RotatedRect r = cv::minAreaRect(contour);
    const double ratio = std::max(r.size.width, r.size.height) /
                         std::max(1.0f, std::min(r.size.width, r.size.height));
    return ratio < 1.08 ? "square" : "rectangle";
  }
  if (n == 5) return "pentagon";
  if (n == 6) return "hexagon";
  cv::Point2f center;
  float radius = 0.f;
  cv::minEnclosingCircle(contour, center, radius);
  const double circularity = cv::contourArea(contour) / (CV_PI * radius * radius);
  if (circularity > 0.85) return "circle";
  return "poly-" + std::to_string(n);
}

// 渲染一帧：面积落在 [min_area, max_area] 内的图形画红色轮廓并标注面积
cv::Mat render(const cv::Mat& img, const std::vector<Shape>& shapes,
               double min_area, double max_area) {
  cv::Mat canvas = img.clone();
  int shown = 0;
  for (const auto& s : shapes) {
    if (s.area < min_area || s.area > max_area) continue;
    ++shown;
    cv::drawContours(canvas, std::vector<std::vector<cv::Point>>{s.contour}, -1,
                     cv::Scalar(0, 0, 255), 2);
    const std::string label = s.name + " " + std::to_string(static_cast<int>(s.area));
    // 标注放在质心略偏下，避免压住图形上边缘
    const cv::Point org(s.centroid.x - 60, s.centroid.y + 5);
    cv::putText(canvas, label, org, cv::FONT_HERSHEY_SIMPLEX, 0.5,
                cv::Scalar(0, 0, 255), 1, cv::LINE_AA);
  }
  cv::putText(canvas, "area range: [" + std::to_string(static_cast<int>(min_area)) + ", " +
                          std::to_string(static_cast<int>(max_area)) + "]  shown: " +
                          std::to_string(shown) + "/" + std::to_string(shapes.size()),
              cv::Point(10, 25), cv::FONT_HERSHEY_SIMPLEX, 0.6, cv::Scalar(0, 0, 0), 2, cv::LINE_AA);
  return canvas;
}

}  // namespace

int main(int argc, char** argv) {
  // 命令行: part2_contour_area [--no-gui] [min_area max_area] [data_dir]
  bool no_gui = false;
  double cli_min = -1, cli_max = -1;
  std::string dir_override;
  std::vector<double> nums;
  for (int i = 1; i < argc; ++i) {
    const std::string arg = argv[i];
    if (arg == "--no-gui") {
      no_gui = true;
    } else if (!arg.empty() && (std::isdigit(arg[0]) || arg[0] == '.')) {
      nums.push_back(std::stod(arg));
    } else {
      dir_override = arg;
    }
  }
  if (nums.size() >= 2) {
    cli_min = nums[0];
    cli_max = nums[1];
  }

  const auto base = task::baseDir(dir_override);
  const cv::Mat img = cv::imread((base / "input" / "shapes.png").string());
  if (img.empty()) {
    std::cerr << "[错误] 无法读取输入图像: " << base / "input" / "shapes.png" << "\n";
    return 1;
  }

  // ---- 步骤 1: 白底彩色图形 -> 反色二值化 -> 外轮廓 ----
  cv::Mat gray, binary;
  cv::cvtColor(img, gray, cv::COLOR_BGR2GRAY);
  cv::GaussianBlur(gray, gray, cv::Size(5, 5), 0);
  // 背景为白色：THRESH_BINARY_INV 让图形变白、背景变黑；Otsu 自动求阈值
  cv::threshold(gray, binary, 0, 255, cv::THRESH_BINARY_INV | cv::THRESH_OTSU);
  cv::morphologyEx(binary, binary, cv::MORPH_CLOSE,
                   cv::getStructuringElement(cv::MORPH_RECT, cv::Size(5, 5)));

  std::vector<std::vector<cv::Point>> contours;
  cv::findContours(binary, contours, cv::RETR_EXTERNAL, cv::CHAIN_APPROX_SIMPLE);

  std::vector<Shape> shapes;
  double max_area = 0.0;
  for (const auto& c : contours) {
    const double area = cv::contourArea(c);
    if (area < 200) continue;  // 过滤噪点
    Shape s;
    s.contour = c;
    s.area = area;
    const cv::Moments m = cv::moments(c);
    s.centroid = cv::Point(cvRound(m.m10 / m.m00), cvRound(m.m01 / m.m00));
    s.name = classifyShape(c);
    shapes.push_back(std::move(s));
    max_area = std::max(max_area, area);
  }
  std::cout << "检测到图形数量: " << shapes.size() << "\n";
  for (const auto& s : shapes)
    std::cout << "  " << s.name << ": 面积 " << static_cast<int>(s.area) << " px\n";

  const double init_min = cli_min >= 0 ? cli_min : 0.0;
  const double init_max = cli_max >= 0 ? cli_max : max_area;
  const auto out_path = base / "output" / "part2_contour_area.png";

  // ---- 步骤 2: 交互模式（滑动条）或无 GUI 降级模式 ----
  const bool try_gui = !no_gui && task::hasDisplay();
  bool gui_ok = false;
  if (try_gui) {
    try {
      const std::string win = "Part2 - Contour Area Filter (press q to save & quit)";
      cv::namedWindow(win, cv::WINDOW_AUTOSIZE);
      // 滑动条以 100px 为步进，覆盖 [0, 最大面积]
      const int max_tick = static_cast<int>(std::ceil(max_area / 100.0));
      int min_tick = static_cast<int>(init_min / 100.0);
      int max_tick_pos = std::min(max_tick, static_cast<int>(std::ceil(init_max / 100.0)));
      cv::createTrackbar("min area x100", win, &min_tick, max_tick);
      cv::createTrackbar("max area x100", win, &max_tick_pos, max_tick);

      cv::Mat frame;
      while (true) {
        double lo = min_tick * 100.0, hi = max_tick_pos * 100.0;
        if (lo > hi) std::swap(lo, hi);  // 容忍用户把两条滑动条拉反
        frame = render(img, shapes, lo, hi);
        cv::imshow(win, frame);
        const int key = cv::waitKey(30) & 0xFF;
        if (key == 'q' || key == 'Q' || key == 27) break;  // q / ESC 退出
      }
      cv::destroyAllWindows();
      task::saveImage(out_path, frame);
      gui_ok = true;
    } catch (const cv::Exception& e) {
      std::cout << "[提示] 窗口创建失败(" << e.what() << ")，降级为无交互模式\n";
    }
  }

  if (!gui_ok) {
    // 无 GUI：按命令行区间（默认全范围）渲染一次并直接保存
    const cv::Mat frame = render(img, shapes, init_min, init_max);
    task::saveImage(out_path, frame);
    std::cout << "[无交互模式] 面积区间 [" << static_cast<int>(init_min) << ", "
              << static_cast<int>(init_max) << "]\n";
  }
  std::cout << "结果已保存: " << out_path << "\n";
  return 0;
}
