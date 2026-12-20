// 带有绘图、调试信息与 main 的装甲板检测算法实现
#include <opencv2/imgcodecs.hpp>
#include <opencv2/highgui.hpp>
#include <opencv2/imgproc.hpp>
#include <iostream>
#include <climits>
#include <cmath>
#include <algorithm>
#include <sys/time.h>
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
void OutlineDraw(Mat &bgr, Mat &img_done, int flag, vector<LightBar> &bars);
void Pair(Mat &bgr, vector<LightBar> &bars);

int main()
{
    timeval start, end;

    string path = "../test/testB1.png";
    Mat img = imread(path);
    gettimeofday(&start, NULL);

    //int color_checked;
    // cin >> color_checked; // 输入1:红;0:蓝;
    // color_checked = 0; // 请在完成程序设计后删除本行

    vector<LightBar> bars;

    // 滑块
    //  namedWindow("Trackbars", (700, 200));
    //  createTrackbar("difmin", "Trackbars", &difmin, 255);

    // 预处理
    //  while (true)
    {
        Mat imgB = img.clone(), imgR = img.clone(), img1 = img.clone(); // 原始图像的副本
        Mat img_preprocessed, img_preprocessed0, img_preprocessed1;        // 预处理图片
        // preprocess(img1, img_preprocessed, color_checked);

        preprocess(imgB, img_preprocessed0, 0); // blue
        preprocess(imgR, img_preprocessed1, 1); // read

        //cv::add(img_preprocessed0, img_preprocessed1, img_preprocessed); //
        // cv::add(img1,imgB,imgR);

        OutlineDraw(img1, img_preprocessed0, 0, bars);
        OutlineDraw(img1, img_preprocessed1, 1, bars);
        /*imshow("image", img1);
        imshow("img_preprocessed", img_preprocessed);*/
        // 校验配对
        for (const auto &bar : bars)
        {
            cout << "center = (" << bar.center.x << ", " << bar.center.y << ")" << endl;
        }

        Pair(img1, bars);

        imshow("image", img1);
        //imshow("img_preprocessed", img_preprocessed);

        gettimeofday(&end, NULL);
        std::cout << (end.tv_sec-start.tv_sec)*1e3+(-start.tv_usec + end.tv_usec) * 1e-3 << std::endl;

        waitKey(0);
    }

    return 0;
}

/// @brief 对图像进行预处理，颜色差分处理，二值化，去噪
/// @param bgr 传入的图像
/// @param img_done 处理完成的图像
/// @param flag 颜色标签
void preprocess(Mat &bgr, Mat &img_done, int flag)
{
    //Mat blur;
    //GaussianBlur(bgr, blur, Size(3, 3), 3, 0);
    // imshow("blur",blur);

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

/// @brief 绘制轮廓,端点
/// @param bgr 传入的图像
/// @param img_done 处理完成的图像
void OutlineDraw(Mat &bgr, Mat &img_done, int flag, vector<LightBar> &bars)
{
    vector<vector<Point>> contours;
    vector<Vec4i> hierarchy;
    findContours(img_done, contours, hierarchy, RETR_EXTERNAL, CHAIN_APPROX_SIMPLE);
    // drawContours(bgr, contours, -1, Scalar(255, 0, 255), 1); // 绘制轮廓

    vector<Rect> boundRect(contours.size());
    vector<pair<Point, Point>> endpoints;

    for (int i = 0; i < contours.size(); i++)
    {
        double area = contourArea(contours[i]);
        // cout << area << endl;
        if (area > 500)
        {

            drawContours(bgr, contours, i, Scalar(255, 0, 255), 1); // 绘制轮廓
            boundRect[i] = boundingRect(contours[i]);
            rectangle(bgr, boundRect[i].tl(), boundRect[i].br(), Scalar(255, 0, 255), 1);
            putText(bgr, "LED", {boundRect[i].x, boundRect[i].y - 5}, FONT_HERSHEY_PLAIN, 1, Scalar(0, 255, 0), 1);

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

            cout << "bar counter" << i << endl;
            cout << ((double)top_pt.x) << "," << min_y << endl;
            cout << ((double)bottom_pt.x) << "," << max_y << endl;

            // cout << "center" << center.x << "," << center.y << endl;

            bars.push_back({top_pt, bottom_pt, center, flag});
            endpoints.push_back({top_pt, bottom_pt});

            // 绘制上下端点（绿色圆点）及中轴线
            circle(bgr, top_pt, 2, Scalar(0, 255, 0), -1);
            circle(bgr, bottom_pt, 2, Scalar(0, 255, 0), -1);
            // line(bgr, top_pt, bottom_pt, Scalar(0, 255, 0), 1);
        }
    }

    // imshow("undo", bgr);
    // imshow("img_done", img_done);
}

void Pair(Mat &bgr, vector<LightBar> &bars)
{
    // 候选配对：同色、长度相近、近似平行、横向分离且上下边基本平行
    struct Candidate
    {
        int i;
        int j;
        float score; // 越小越优
    };
    // 颜色组
    const Scalar armorColors[2] = {Scalar(255, 255, 0), Scalar(0, 128, 255)};
    // 角标名
    const char *cornerNames[4] = {"TL", "BL", "BR", "TR"};
    // 候选组
    vector<Candidate> candidates;
    int n = (int)bars.size();

    for (int i = 0; i < n; i++)
    {
        for (int j = i + 1; j < n; j++)
        {
            // 引用别名
            const LightBar &a = bars[i];
            const LightBar &b = bars[j];

            // 仅同色灯条可配对
            if (a.color != b.color)
            {
                continue;
            }

            // 上下端点构成灯条主轴
            Point2f aTop((float)a.top.x, (float)a.top.y);
            Point2f aBottom((float)a.bottom.x, (float)a.bottom.y);
            Point2f bTop((float)b.top.x, (float)b.top.y);
            Point2f bBottom((float)b.bottom.x, (float)b.bottom.y);
            // 获得灯条轴的向量
            Point2f aAxis = aBottom - aTop;
            Point2f bAxis = bBottom - bTop;
            // 计算出灯条的长度
            float aLen = norm(aAxis);
            float bLen = norm(bAxis);
            // 根据长度判断灯条是否合理?
            if (aLen < 1.f || bLen < 1.f)
            {
                continue;
            }
            // 把向量变成单位向量
            aAxis *= 1.f / aLen;
            bAxis *= 1.f / bLen;

            // 平行度
            float DotProduct = aAxis.dot(bAxis);            // 单位向量的点积就是余弦值
            DotProduct = min(1.f, max(-1.f, DotProduct));   // 限制范围
            float radian = acosf(DotProduct);               // 求弧度
            float tiltDiff = radian * 180.f / (float)CV_PI; // 求角度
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
            if (dist < 10.f) // 中心点之间太近排除
            {
                continue;
            }
            float distRatio = dist / avgLen; // 长宽比
            if (distRatio < 0.75f || distRatio > 5.0f)
            {
                continue;
            }

            // 以两灯条平均主轴为准，中心连线应近似垂直于灯条主轴
            Point2f axis = aAxis + bAxis; // 灯条主轴
            float axisLen = norm(axis);
            if (axisLen < 1e-6f)
            {
                continue;
            }
            axis *= 1.f / axisLen;
            Point2f perp(axis.y, -axis.x); // 与主轴垂直的向量

            float lateral = fabs(diff.dot(perp));  // 横向间距
            float vertical = fabs(diff.dot(axis)); // 中心高低差
            if (lateral < 10.f)                    // 横间距过少
            {
                continue;
            }
            if (vertical > 0.65f * lateral) // 倾斜过大
            {
                continue;
            }

            // 上下边（对应端点连线）：长度比例、与垂直主轴方向的夹角、上下边平行度
            Point2f topVec = bTop - aTop;       // 上端点连线
            Point2f botVec = bBottom - aBottom; // 下端点连线
            float topLen = norm(topVec);
            float botLen = norm(botVec);
            if (topLen < 10.f || botLen < 10.f) // 间距过小
            {
                continue;
            }

            float aspect = 0.5f * (topLen + botLen) / avgLen; // 平均长宽比
            if (aspect < 0.75f || aspect > 5.0f)              // 过窄过扁
            {
                continue;
            }

            float topAng = acosf(min(1.f, fabs(topVec.dot(perp)) / topLen)) * 180.f / (float)CV_PI;              // 上端连线与水平轴的角度
            float botAng = acosf(min(1.f, fabs(botVec.dot(perp)) / botLen)) * 180.f / (float)CV_PI;              // 下端连线与水平轴的角度
            float parAng = acosf(min(1.f, fabs(topVec.dot(botVec)) / (topLen * botLen))) * 180.f / (float)CV_PI; // 上端连线与下端连线的角度
            if (topAng > 42.f || botAng > 42.f || parAng > 30.f)                                                 // 水平旋转严重
            {
                continue;
            }

            // 加权评分：越小越优
            float score = tiltDiff / 20.f + (maxLen / minLen - 1.f) * 2.0f + fabs(distRatio - 1.8f) * 0.3f + vertical / avgLen * 1.0f + (topAng + botAng) / 180.f * 0.6f + parAng / 90.f * 0.6f;

            candidates.push_back({i, j, score});
        }
    }

    // 排序，按分数升序
    sort(candidates.begin(), candidates.end(),
         [](const Candidate &x, const Candidate &y)
         {
             return x.score < y.score;
         });

    // 是否配对数组
    vector<bool> used(bars.size(), false);
    // 装甲板信息
    struct ArmorItem
    {
        vector<Point2f> corners; // 顺序：左上、左下、右下、右上
        Point2f center;
        int color;
        float score;
    };
    // 定义合格装甲板组
    vector<ArmorItem> armors;
    // 按照得分写入信息
    for (const Candidate &cand : candidates)
    {
        if (used[cand.i] || used[cand.j]) // 如果任一灯条已用，跳过
        {
            continue;
        }

        const LightBar *left = &bars[cand.i];
        const LightBar *right = &bars[cand.j];

        // 按中心 x 确定左右
        if (left->center.x > right->center.x)
        {
            swap(left, right);
        }

        ArmorItem armor;
        armor.color = left->color;
        armor.score = cand.score;
        // 顶点顺序：左上、左下、右下、右上
        armor.corners = {
            Point2f(left->top),     // 左上
            Point2f(left->bottom),  // 左下
            Point2f(right->bottom), // 右下
            Point2f(right->top)     // 右上
        };
        armor.center = (armor.corners[0] + armor.corners[1] +
                        armor.corners[2] + armor.corners[3]) *
                       0.25f;
        // 写入
        armors.push_back(armor);
        used[cand.i] = true;
        used[cand.j] = true;
    }
    // 绘制装甲板四角点连线、中心点与调试信息
    for (size_t k = 0; k < armors.size(); k++)
    {
        const ArmorItem &a = armors[k];
        // 选择适合的颜色
        const Scalar c = armorColors[a.color];
        // 四角点连线
        for (int t = 0; t < 4; ++t)
        {
            line(bgr, a.corners[t], a.corners[(t + 1) % 4], c, 1);
        }
        // 中心点
        circle(bgr, a.center, 2, Scalar(0, 255, 0), -1);
        circle(bgr, a.center, 3, c, 2);

        // 角点标注
        for (int t = 0; t < 4; ++t)
        {
            putText(bgr, cornerNames[t], a.corners[t] + Point2f(5.f, -5.f),
                    FONT_HERSHEY_SIMPLEX, 0.45, Scalar(255, 255, 255), 1);
        }

        // 装甲板标签
        float topY = min(min(a.corners[0].y, a.corners[1].y),
                         min(a.corners[2].y, a.corners[3].y)); // 找到最小的角点y
        Point labelOrg(cvRound(a.corners[0].x), cvRound(topY - 28));
        putText(bgr, string("Armor") + to_string(k) + (a.color == 0 ? "-BLUE" : "-RED"),
                labelOrg, FONT_HERSHEY_SIMPLEX, 0.6, c, 2);

        cout << "[Armor] id=" << k << " color=" << (a.color == 0 ? "BLUE" : "RED")
             << " TL=(" << a.corners[0].x << "," << a.corners[0].y << ")"
             << " BL=(" << a.corners[1].x << "," << a.corners[1].y << ")"
             << " BR=(" << a.corners[2].x << "," << a.corners[2].y << ")"
             << " TR=(" << a.corners[3].x << "," << a.corners[3].y << ")"
             << " center=(" << a.center.x << "," << a.center.y << ")"
             << " score=" << a.score << endl;
        /* code */
    }

    if (armors.empty())
    {
        cout << "[Armor] 未检测到装甲板" << endl;
    }
}
