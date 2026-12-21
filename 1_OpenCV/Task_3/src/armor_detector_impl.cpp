
// armor_detector_impl.cpp
// 不带绘图与调试信息的装甲板检测算法实现，编译为动态库
#include <opencv2/imgcodecs.hpp>
#include <opencv2/imgproc.hpp>
#include <iostream>
#include <climits>
#include <cmath>
#include <algorithm>
#include <vector>

using namespace cv;
using namespace std;

int difmin = 90;

struct LightBar
{
    Point top, bottom;
    Point2f center;
    int color;
};

void preprocess(Mat &bgr, Mat &img_done, int flag);
void findBars(Mat &bgr, Mat &img_done, int flag, vector<LightBar> &bars);
void Pair(Mat &bgr, vector<LightBar> &bars, vector<vector<Point2i>> &result);

// 公开接口声明
std::vector<std::vector<cv::Point2i>> Detect(const cv::Mat& bgr);

/// @brief 对图像进行预处理，颜色差分处理，二值化，去噪
/// @param bgr 传入的图像
/// @param img_done 处理完成的图像
/// @param flag 颜色标签
void preprocess(Mat &bgr, Mat &img_done, int flag)
{
    //Mat blur;
    //GaussianBlur(bgr, blur, Size(3, 3), 3, 0);

    vector<Mat> ch;
    split(bgr, ch);

    if (1 == flag)
    {
        subtract(ch[2], ch[0], img_done);
    }
    else
    {
        subtract(ch[0], ch[2], img_done);
    }

    //GaussianBlur(img_done, img_done, Size(3, 3), 3, 3);
    threshold(img_done, img_done, difmin, 255, THRESH_BINARY); // 二值化

    Mat kernal = getStructuringElement(MORPH_RECT, Size(3, 3)); // 开运算,去除噪点
    erode(img_done, img_done, kernal);
    dilate(img_done, img_done, kernal);
    kernal = getStructuringElement(MORPH_RECT, Size(15, 15)); // 闭运算,去除空心
    dilate(img_done, img_done, kernal);
    erode(img_done, img_done, kernal);
}

/// @brief 提取灯条端点（原 OutlineDraw，去掉所有绘图与打印）
/// @param bgr 保留参数名以兼容原定义（不绘图，实际未使用）
/// @param img_done 二值化图像
/// @param flag 颜色标签 0:蓝 1:红
/// @param bars 输出灯条
void findBars(Mat &bgr, Mat &img_done, int flag, vector<LightBar> &bars)
{
    (void)bgr; // 不绘图，避免未使用参数警告

    vector<vector<Point>> contours;
    vector<Vec4i> hierarchy;
    findContours(img_done, contours, hierarchy, RETR_EXTERNAL, CHAIN_APPROX_SIMPLE);

    for (int i = 0; i < (int)contours.size(); i++)
    {
        double area = contourArea(contours[i]);
        if (area > 500)
        {
            // 寻找该 contours[i] 中 y 最小(上)和 y 最大(下)的点
            int min_y = INT_MAX, max_y = INT_MIN;
            long long sum_x_min = 0, sum_x_max = 0;
            int cnt_min = 0, cnt_max = 0;
            for (const Point &pt : contours[i])
            {
                if (pt.y < min_y)
                {
                    min_y = pt.y;
                    sum_x_min = pt.x;
                    cnt_min = 1;
                }
                else if (pt.y == min_y)
                {
                    sum_x_min += pt.x;
                    cnt_min++;
                }

                if (pt.y > max_y)
                {
                    max_y = pt.y;
                    sum_x_max = pt.x;
                    cnt_max = 1;
                }
                else if (pt.y == max_y)
                {
                    sum_x_max += pt.x;
                    cnt_max++;
                }
            }

            // 多个相同最值时取 x 平均值
            Point top_pt(cvRound((double)sum_x_min / cnt_min), min_y);
            Point bottom_pt(cvRound((double)sum_x_max / cnt_max), max_y);

            Point center((top_pt.x + bottom_pt.x) / 2, (top_pt.y + bottom_pt.y) / 2);

            bars.push_back({top_pt, bottom_pt, center, flag});
        }
    }
}

/// @brief 灯条配对（原 Pair，去掉所有绘图与打印，改为输出四点坐标）
/// @param bgr 保留参数名以兼容原定义（不绘图，实际未使用）
/// @param bars 灯条列表
/// @param result 输出装甲板四个顶点：左上、左下、右下、右上
void Pair(Mat &bgr, vector<LightBar> &bars, vector<vector<Point2i>> &result)
{
    (void)bgr;

    struct Candidate
    {
        int i;
        int j;
        float score; // 越小越优
    };

    vector<Candidate> candidates;
    int n = (int)bars.size();

    for (int i = 0; i < n; i++)
    {
        for (int j = i + 1; j < n; j++)
        {
            const LightBar &a = bars[i];
            const LightBar &b = bars[j];

            // 仅同色灯条可配对
            if (a.color != b.color)
            {
                continue;
            }

            Point2f aTop((float)a.top.x, (float)a.top.y);
            Point2f aBottom((float)a.bottom.x, (float)a.bottom.y);
            Point2f bTop((float)b.top.x, (float)b.top.y);
            Point2f bBottom((float)b.bottom.x, (float)b.bottom.y);

            Point2f aAxis = aBottom - aTop;
            Point2f bAxis = bBottom - bTop;

            float aLen = norm(aAxis);
            float bLen = norm(bAxis);
            if (aLen < 1.f || bLen < 1.f)
            {
                continue;
            }

            aAxis *= 1.f / aLen;
            bAxis *= 1.f / bLen;

            // 平行度
            float DotProduct = aAxis.dot(bAxis);
            DotProduct = min(1.f, max(-1.f, DotProduct));
            float radian = acosf(DotProduct);
            float tiltDiff = radian * 180.f / (float)CV_PI;
            if (tiltDiff > 30.f)
            {
                continue;
            }

            // 长度相似度
            float maxLen = max(aLen, bLen);
            float minLen = min(aLen, bLen);
            if (maxLen / minLen > 1.90f)
            {
                continue;
            }
            float avgLen = (aLen + bLen) * 0.5f;

            // 两灯条中心距与灯条长度之比
            Point2f diff = b.center - a.center;
            float dist = norm(diff);
            if (dist < 10.f)
            {
                continue;
            }
            float distRatio = dist / avgLen;
            if (distRatio < 0.75f || distRatio > 5.0f)
            {
                continue;
            }

            // 以两灯条平均主轴为准，中心连线应近似垂直于灯条主轴
            Point2f axis = aAxis + bAxis;
            float axisLen = norm(axis);
            if (axisLen < 1e-6f)
            {
                continue;
            }
            axis *= 1.f / axisLen;
            Point2f perp(axis.y, -axis.x);

            float lateral = fabs(diff.dot(perp));
            float vertical = fabs(diff.dot(axis));
            if (lateral < 10.f)
            {
                continue;
            }
            if (vertical > 0.65f * lateral)
            {
                continue;
            }

            // 上下边
            Point2f topVec = bTop - aTop;
            Point2f botVec = bBottom - aBottom;
            float topLen = norm(topVec);
            float botLen = norm(botVec);
            if (topLen < 10.f || botLen < 10.f)
            {
                continue;
            }

            float aspect = 0.5f * (topLen + botLen) / avgLen;
            if (aspect < 0.75f || aspect > 5.0f)
            {
                continue;
            }

            float topAng = acosf(min(1.f, fabs(topVec.dot(perp)) / topLen)) * 180.f / (float)CV_PI;
            float botAng = acosf(min(1.f, fabs(botVec.dot(perp)) / botLen)) * 180.f / (float)CV_PI;
            float parAng = acosf(min(1.f, fabs(topVec.dot(botVec)) / (topLen * botLen))) * 180.f / (float)CV_PI;
            if (topAng > 42.f || botAng > 42.f || parAng > 30.f)
            {
                continue;
            }

            float score = tiltDiff / 20.f + (maxLen / minLen - 1.f) * 2.0f + fabs(distRatio - 1.8f) * 0.3f + vertical / avgLen * 1.0f + (topAng + botAng) / 180.f * 0.6f + parAng / 90.f * 0.6f;

            candidates.push_back({i, j, score});
        }
    }

    sort(candidates.begin(), candidates.end(),
         [](const Candidate &x, const Candidate &y)
         {
             return x.score < y.score;
         });

    vector<bool> used(bars.size(), false);

    for (const Candidate &cand : candidates)
    {
        if (used[cand.i] || used[cand.j])
        {
            continue;
        }

        const LightBar *left = &bars[cand.i];
        const LightBar *right = &bars[cand.j];

        if (left->center.x > right->center.x)
        {
            swap(left, right);
        }

        // 左上、左下、右下、右上
        result.push_back({
            Point2i(left->top),
            Point2i(left->bottom),
            Point2i(right->bottom),
            Point2i(right->top)
        });

        used[cand.i] = true;
        used[cand.j] = true;
    }
}

/// @brief 公开接口：同时识别红色与蓝色装甲板
/// @param bgr 输入 BGR 图像
/// @return 第一维为装甲板数量，第二维为每个装甲板的四个顶点(左上、左下、右下、右上)，无检测返回 {}
std::vector<std::vector<cv::Point2i>> Detect(const cv::Mat& bgr)
{
    std::vector<std::vector<cv::Point2i>> result;

    if (bgr.empty())
    {
        return result;
    }

    // preprocess 参数非 const，这里拷贝一份保证不修改输入
    Mat img = bgr.clone();

    vector<LightBar> bars;
    Mat img_preprocessed0, img_preprocessed1;

    preprocess(img, img_preprocessed0, 0); // blue
    preprocess(img, img_preprocessed1, 1); // red

    findBars(img, img_preprocessed0, 0, bars);
    findBars(img, img_preprocessed1, 1, bars);

    Pair(img, bars, result);

    return result;
}