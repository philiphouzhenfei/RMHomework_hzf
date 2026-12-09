//这是ai版

// ============================================================================
// Part 1: 硬币提取
//   1. 检测所有硬币的外轮廓（含相互粘连的硬币）
//   2. 将每枚硬币单独截取保存到 output/part1_coin_XX.png
//   3. 在原图上绘制轮廓（品红）与圆心（绿点），保存 output/part1_coins_result.png
//
// 核心思路：Hough 圆检测提供"每枚硬币一个种子"，再用分水岭把粘连硬币
// 精确切开，最后对每个分割区域 findContours 得到真实外轮廓。
// 详细解析见 README.md。
// ============================================================================
#include <opencv2/core.hpp>
#include <opencv2/imgproc.hpp>
#include <opencv2/imgcodecs.hpp>
#include <opencv2/highgui.hpp>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <sstream>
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

// 按"先行后列"给硬币排序：y 坐标按 60px 分桶视为同一行，行内按 x 升序。
// 这样输出编号与肉眼阅读顺序一致，便于核对。
void sortCircles(std::vector<cv::Vec3f>& circles) {
  std::sort(circles.begin(), circles.end(), [](const cv::Vec3f& a, const cv::Vec3f& b) {
    const int row_a = cvRound(a[1] / 60.0f), row_b = cvRound(b[1] / 60.0f);
    if (row_a != row_b) return row_a < row_b;
    return a[0] < b[0];
  });
}

// 用 Hough 圆心构造分水岭标记图：
//   背景 = 1；第 i 枚硬币的核心 = i + 2；核心与外圈之间的环带 = 0（待分水岭判定）
cv::Mat buildMarkers(const cv::Size& size, const std::vector<cv::Vec3f>& circles) {
  cv::Mat markers(size, CV_32S, cv::Scalar(1));  // 默认全部为背景
  cv::Mat unknown(size, CV_8U, cv::Scalar(0));
  for (const auto& c : circles) {
    const cv::Point center(cvRound(c[0]), cvRound(c[1]));
    cv::circle(unknown, center, cvRound(1.2f * c[2]), cv::Scalar(255), cv::FILLED);
  }
  markers.setTo(0, unknown);  // 硬币可能出现的环带全部置为"未知"
  for (size_t i = 0; i < circles.size(); ++i) {
    const cv::Point center(cvRound(circles[i][0]), cvRound(circles[i][1]));
    // 0.55r 的核心区域一定属于该硬币，作为确定性种子
    cv::circle(markers, center, cvRound(0.55f * circles[i][2]), cv::Scalar(static_cast<int>(i) + 2), cv::FILLED);
  }
  return markers;
}

}  // namespace

int main(int argc, char** argv) {
  const auto base = task::baseDir(argc > 1 ? argv[1] : "");
  const auto input_path = base / "input" / "coins.png";
  const auto output_dir = base / "output";

  const cv::Mat img = cv::imread(input_path.string());
  if (img.empty()) {
    std::cerr << "[错误] 无法读取输入图像: " << input_path << "\n";
    return 1;
  }

  // ---- 步骤 1: 预处理 + Hough 圆检测 ----
  cv::Mat gray;
  cv::cvtColor(img, gray, cv::COLOR_BGR2GRAY);
  cv::medianBlur(gray, gray, 5);  // 中值滤波抑制币面纹理，保留边缘

  std::vector<cv::Vec3f> circles;
  // minDist=60: 两枚硬币圆心最小间距；半径范围 30~65 覆盖图中大小硬币。
  // param2=30 为累加器阈值，在本图上稳定检出全部 45 枚且无虚警。
  cv::HoughCircles(gray, circles, cv::HOUGH_GRADIENT, /*dp=*/1.0, /*minDist=*/60,
                   /*param1=*/100, /*param2=*/30, /*minRadius=*/30, /*maxRadius=*/65);
  if (circles.empty()) {
    std::cerr << "[错误] 未检测到任何硬币\n";
    return 1;
  }
  sortCircles(circles);
  std::cout << "检测到硬币数量: " << circles.size() << "\n";

  // ---- 步骤 2: 分水岭分割，把粘连硬币按种子切开 ----
  cv::Mat markers = buildMarkers(img.size(), circles);
  cv::watershed(img, markers);  // 结果: 每像素 = 区域编号，边界 = -1

  // ---- 步骤 3: 逐枚提取外轮廓、裁剪保存、绘制标注 ----
  cv::Mat result = img.clone();
  int saved = 0;
  for (size_t i = 0; i < circles.size(); ++i) {
    const int label = static_cast<int>(i) + 2;

    // 取出第 i 枚硬币的分割掩码
    cv::Mat mask;
    cv::compare(markers, label, mask, cv::CMP_EQ);

    std::vector<std::vector<cv::Point>> contours;
    cv::findContours(mask, contours, cv::RETR_EXTERNAL, cv::CHAIN_APPROX_SIMPLE);
    if (contours.empty()) {
      std::cerr << "[警告] 第 " << i + 1 << " 枚硬币分割结果为空，跳过\n";
      continue;
    }
    const auto contour = *std::max_element(
        contours.begin(), contours.end(),
        [](const auto& a, const auto& b) { return cv::contourArea(a) < cv::contourArea(b); });

    // 外接矩形裁剪 + 掩码抠图：轮廓外像素置黑，得到干净的单枚硬币图
    const cv::Rect box = cv::boundingRect(contour);
    cv::Mat crop = img(box).clone();
    crop.setTo(cv::Scalar(0, 0, 0), mask(box) == 0);

    std::ostringstream name;
    name << "part1_coin_" << std::setw(2) << std::setfill('0') << i + 1 << ".png";
    if (task::saveImage(output_dir / name.str(), crop)) ++saved;

    // 在原图上绘制外轮廓（品红）与圆心（绿色实心点）
    cv::drawContours(result, std::vector<std::vector<cv::Point>>{contour}, -1,
                     cv::Scalar(255, 0, 255), 2);
    cv::Point2f center;
    float radius = 0.f;
    cv::minEnclosingCircle(contour, center, radius);
    cv::circle(result, center, 3, cv::Scalar(0, 255, 0), cv::FILLED);

    std::cout << "  硬币 " << std::setw(2) << i + 1 << ": 圆心(" << cvRound(center.x) << ", "
              << cvRound(center.y) << ") 面积 " << static_cast<int>(cv::contourArea(contour)) << " px\n";
  }

  task::saveImage(output_dir / "part1_coins_result.png", result);
  std::cout << "已保存单枚硬币裁剪 " << saved << " 张，结果图 output/part1_coins_result.png\n";

  // 有图形环境时展示结果，按任意键关闭窗口（服务器环境自动跳过）
  if (task::hasDisplay()) {
    try {
      cv::imshow("part1_coins_result", result);
      cv::waitKey(0);
      cv::destroyAllWindows();
    } catch (const cv::Exception&) {
      std::cout << "[提示] 当前环境不支持窗口显示，已跳过展示\n";
    }
  }
  return saved == static_cast<int>(circles.size()) ? 0 : 2;
}
