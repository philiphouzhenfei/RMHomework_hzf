// 带有绘图、调试信息与 main 的装甲板检测算法实现
#include <opencv2/imgcodecs.hpp>
#include <opencv2/highgui.hpp>
#include <opencv2/imgproc.hpp>
#include <iostream>
#include <climits>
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
void Pair(Mat &bgr,vector<LightBar> &bars);

int main()
{
    string path = "../test/testB1.png";
    Mat img = imread(path);

    int color_checked;
    // cin >> color_checked; // 输入1:红;0:蓝;
    // color_checked = 0; // 请在完成程序设计后删除本行

    vector<LightBar> bars;

    // 滑块
    //  namedWindow("Trackbars", (700, 200));
    //  createTrackbar("difmin", "Trackbars", &difmin, 255);

    // 预处理
    //  while (true)
    {
        Mat imgB = imread(path), imgR = imread(path), img1 = imread(path); // 原始图像的副本
        Mat img_preprocessed, img_preprocessed0, img_preprocessed1;        // 预处理图片
        // preprocess(img1, img_preprocessed, color_checked);

        preprocess(imgB, img_preprocessed0, 0); // blue
        preprocess(imgR, img_preprocessed1, 1); // read

        cv::add(img_preprocessed0, img_preprocessed1, img_preprocessed); //
        // cv::add(img1,imgB,imgR);

        OutlineDraw(img1, img_preprocessed0, 0, bars);
        OutlineDraw(img1, img_preprocessed1, 1, bars);
        imshow("image", img1);
        imshow("img_preprocessed", img_preprocessed);
        // 校验配对
        for (const auto &bar : bars)
        {
            cout << "center = (" << bar.center.x << ", "<< bar.center.y << ")" << endl;
        }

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
    Mat blur;
    GaussianBlur(bgr, blur, Size(3, 3), 3, 0);
    // imshow("blur",blur);

    vector<Mat> ch;
    split(blur, ch);

    if (1 == flag)
    {
        subtract(ch[2], ch[0], img_done);
    }
    else
    {
        subtract(ch[0], ch[2], img_done);
    }

    GaussianBlur(img_done, img_done, Size(3, 3), 3, 3);
    threshold(img_done, img_done, difmin, 255, THRESH_BINARY); // 二值化

    Mat kernal = getStructuringElement(MORPH_RECT, Size(7, 7)); // 开运算,去除噪点
    erode(img_done, img_done, kernal);
    // dilate(img_done, img_done, kernal);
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

            //cout << "center" << center.x << "," << center.y << endl;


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

void Pair(Mat &bgr,vector<LightBar> &bars)
{
    for (const auto &bar : bars)
    {
        if (bar.color==0)
        {
            /* code */
        }
        else
        {
            continue;
        }
    }
    for (const auto &bar : bars)
    {
        if (bar.color==1)
        {
            /* code */
        }
        else
        {
            continue;
        }
    }
}





