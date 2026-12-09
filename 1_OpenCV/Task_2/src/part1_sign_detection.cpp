//这是ai

// ============================================================================
// Task_2 Part 1: 蓝色与绿色指示牌提取
//   1. 在 images/ 的每张图中分别定位蓝色、绿色指示牌，用矩形框出
//   2. 透视变换把指示牌"拉正"，裁剪写入 blue/、green/ 文件夹
//   3. 带检测框的结果图保存到 output/part1_result_N.png
//
// 核心思路：HSV 颜色分割 -> 形态学去噪 -> 最大外轮廓 -> 凸包 + 多边形逼近
// 得到四边形 -> getPerspectiveTransform + warpPerspective 拉正。
// 详细解析见 README.md。
// ============================================================================
#include <opencv2/core.hpp>
#include <opencv2/imgproc.hpp>
#include <opencv2/imgcodecs.hpp>
#include <opencv2/highgui.hpp>

#include <algorithm>
#include <array>
#include <cmath>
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
}  // namespace task

namespace {

namespace fs = std::filesystem;

// 颜色区间（OpenCV HSV: H∈[0,180), S/V∈[0,255]）。
// S、V 下限取 120 是关键：指示牌颜色鲜艳且受光均匀，而背景树叶虽同为
// 绿色但偏暗、饱和度低，提高下限即可把树叶整体排除。
const cv::Scalar kBlueLo(95, 120, 120), kBlueHi(130, 255, 255);
const cv::Scalar kGreenLo(55, 120, 120), kGreenHi(90, 255, 255);

// 把四边形顶点整理为固定顺序: 左上、右上、右下、左下。
// 依据: 左上 x+y 最小，右下 x+y 最大；右上 y-x 最小，左下 y-x 最大。
std::array<cv::Point2f, 4> orderQuad(const std::vector<cv::Point2f>& pts) {
  std::array<cv::Point2f, 4> q{};
  double min_sum = 1e18, max_sum = -1e18, min_diff = 1e18, max_diff = -1e18;
  for (const auto& p : pts) {
    const double s = p.x + p.y, d = p.y - p.x;
    if (s < min_sum) { min_sum = s; q[0] = p; }
    if (s > max_sum) { max_sum = s; q[2] = p; }
    if (d < min_diff) { min_diff = d; q[1] = p; }
    if (d > max_diff) { max_diff = d; q[3] = p; }
  }
  return q;
}

struct Detection {
  std::array<cv::Point2f, 4> quad;  // 排序后的四角
  double area = 0.0;
};

// 在图中检测指定颜色的指示牌：返回面积最大的合格连通域
bool detectSign(const cv::Mat& bgr, const cv::Scalar& lo, const cv::Scalar& hi,
                Detection& det) {
  cv::Mat hsv, mask;
  cv::cvtColor(bgr, hsv, cv::COLOR_BGR2HSV);
  cv::inRange(hsv, lo, hi, mask);

  // 先闭运算填补牌面白色文字/箭头造成的空洞，再开运算去掉零散噪点
  const cv::Mat kernel = cv::getStructuringElement(cv::MORPH_RECT, cv::Size(5, 5));
  cv::morphologyEx(mask, mask, cv::MORPH_CLOSE, kernel, cv::Point(-1, -1), 3);
  cv::morphologyEx(mask, mask, cv::MORPH_OPEN, kernel);

  std::vector<std::vector<cv::Point>> contours;
  cv::findContours(mask, contours, cv::RETR_EXTERNAL, cv::CHAIN_APPROX_SIMPLE);
  if (contours.empty()) return false;
  const auto& c = *std::max_element(
      contours.begin(), contours.end(),
      [](const auto& a, const auto& b) { return cv::contourArea(a) < cv::contourArea(b); });
  det.area = cv::contourArea(c);
  if (det.area < 2000) return false;  // 面积门槛，排除小色块

  // 凸包抹平边缘毛刺，再按比例精度逼近多边形；理想结果是四边形
  std::vector<cv::Point> hull;
  cv::convexHull(c, hull);
  std::vector<cv::Point> approx;
  cv::approxPolyDP(hull, approx, 0.02 * cv::arcLength(hull, true), true);

  std::vector<cv::Point2f> corners;
  if (approx.size() == 4) {
    for (const auto& p : approx) corners.emplace_back(p);
  } else {
    // 逼近失败（角点被遮挡/圆角化）时退回最小外接旋转矩形的四角
    cv::Point2f box[4];
    cv::minAreaRect(c).points(box);
    corners.assign(box, box + 4);
  }
  det.quad = orderQuad(corners);
  return true;
}

// 透视变换拉正: 以四边形四角为源点，映射到正立矩形。
// 目标宽高取对边长度的较大者，尽量保留原始分辨率。
cv::Mat rectify(const cv::Mat& bgr, const std::array<cv::Point2f, 4>& quad) {
  // 四角向外扩 2%，把掩码边缘漏掉的白色包边一并收进裁剪结果
  cv::Point2f center(0, 0);
  for (const auto& p : quad) center += p;
  center *= 0.25f;
  std::array<cv::Point2f, 4> src;
  for (size_t i = 0; i < 4; ++i) src[i] = center + (quad[i] - center) * 1.02f;

  const int w = static_cast<int>(std::max(cv::norm(src[0] - src[1]), cv::norm(src[3] - src[2])));
  const int h = static_cast<int>(std::max(cv::norm(src[0] - src[3]), cv::norm(src[1] - src[2])));
  const std::array<cv::Point2f, 4> dst = {
      cv::Point2f(0, 0), cv::Point2f(w - 1.f, 0),
      cv::Point2f(w - 1.f, h - 1.f), cv::Point2f(0, h - 1.f)};
  const cv::Mat M = cv::getPerspectiveTransform(src, dst);
  cv::Mat warped;
  cv::warpPerspective(bgr, warped, M, cv::Size(w, h), cv::INTER_LINEAR, cv::BORDER_REPLICATE);
  // 指示牌为横向牌面：若结果竖置（拍摄旋转约 90°），顺时针转回横置
  if (warped.rows > warped.cols) cv::rotate(warped, warped, cv::ROTATE_90_CLOCKWISE);
  return warped;
}

}  // namespace

int main(int argc, char** argv) {
  const auto base = task::baseDir(argc > 1 ? argv[1] : "");
  const auto images_dir = base / "images";

  // 收集 images/ 下全部 png，按文件名排序，保证输出编号稳定
  std::vector<fs::path> inputs;
  for (const auto& entry : fs::directory_iterator(images_dir)) {
    if (entry.is_regular_file() && entry.path().extension() == ".png")
      inputs.push_back(entry.path());
  }
  std::sort(inputs.begin(), inputs.end());
  if (inputs.empty()) {
    std::cerr << "[错误] images/ 下没有输入图像\n";
    return 1;
  }

  struct Target { const char* name; cv::Scalar lo, hi; };
  const std::array<Target, 2> targets = {
      Target{"blue", kBlueLo, kBlueHi}, Target{"green", kGreenLo, kGreenHi}};

  int total_saved = 0;
  for (size_t i = 0; i < inputs.size(); ++i) {
    const cv::Mat img = cv::imread(inputs[i].string());
    if (img.empty()) {
      std::cerr << "[警告] 无法读取 " << inputs[i] << "，跳过\n";
      continue;
    }
    cv::Mat annotated = img.clone();
    std::cout << "== " << inputs[i].filename().string() << " ==\n";

    for (const auto& t : targets) {
      Detection det;
      if (!detectSign(img, t.lo, t.hi, det)) {
        std::cerr << "[警告] 未检测到 " << t.name << " 指示牌\n";
        continue;
      }
      // 1) 拉正 + 裁剪，写入 blue/ 或 green/
      const cv::Mat crop = rectify(img, det.quad);
      const std::string crop_name =
          std::string("part1_") + t.name + "_" + std::to_string(i + 1) + ".png";
      if (task::saveImage(base / t.name / crop_name, crop)) ++total_saved;

      // 2) 在原图上用红色矩形（四边形）框出指示牌
      std::vector<cv::Point> quad_int;
      for (const auto& p : det.quad) quad_int.emplace_back(cvRound(p.x), cvRound(p.y));
      cv::polylines(annotated, quad_int, true, cv::Scalar(0, 0, 255), 3);
      cv::putText(annotated, t.name, quad_int[0] + cv::Point(0, -8),
                  cv::FONT_HERSHEY_SIMPLEX, 0.8, cv::Scalar(0, 0, 255), 2, cv::LINE_AA);

      std::cout << "  " << t.name << ": 面积 " << static_cast<int>(det.area)
                << " px, 拉正尺寸 " << crop.cols << "x" << crop.rows << "\n";
    }
    const std::string result_name = "part1_result_" + std::to_string(i + 1) + ".png";
    task::saveImage(base / "output" / result_name, annotated);
  }

  std::cout << "共保存指示牌裁剪 " << total_saved << " 张（预期 " << inputs.size() * 2 << "）\n";
  return total_saved == static_cast<int>(inputs.size()) * 2 ? 0 : 2;
}
