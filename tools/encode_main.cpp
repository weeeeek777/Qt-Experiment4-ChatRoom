#include <QGuiApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QMediaCaptureSession>
#include <QMediaFormat>
#include <QMediaRecorder>
#include <QStringConverter>
#include <QTextStream>
#include <QThread>
#include <QUrl>
#include <QVideoFrame>
#include <QVideoFrameFormat>
#include <QVideoFrameInput>

#include <functional>
#include <vector>

namespace {

bool waitUntil(const std::function<bool()> &predicate, int timeoutMs)
{
    QElapsedTimer timer;
    timer.start();
    while (!predicate()) {
        if (timer.elapsed() > timeoutMs)
            return false;
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        QThread::msleep(5);
    }
    QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    return true;
}

struct FrameStamp
{
    int index = 0;
    qint64 milliseconds = 0;
};

} // namespace

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("ChatVideoEncoder"));

    if (argc < 3) {
        qCritical("用法：ChatVideoEncoder <frames 目录> <输出 mp4>");
        return 2;
    }

    const QString frameDir = QString::fromLocal8Bit(argv[1]);
    const QString outputFile = QFileInfo(QString::fromLocal8Bit(argv[2])).absoluteFilePath();
    QDir().mkpath(QFileInfo(outputFile).absolutePath());
    const QString stampFile = frameDir + QStringLiteral("/timestamps.csv");

    QFile stamps(stampFile);
    if (!stamps.open(QIODevice::ReadOnly | QIODevice::Text)) {
        qCritical("无法读取帧时间戳文件：%s", qPrintable(stampFile));
        return 1;
    }
    std::vector<FrameStamp> timeline;
    QTextStream in(&stamps);
    in.setEncoding(QStringConverter::Utf8);
    bool firstLine = true;
    while (!in.atEnd()) {
        const QString line = in.readLine().trimmed();
        if (line.isEmpty())
            continue;
        if (firstLine) {
            firstLine = false;
            continue;
        }
        const QStringList parts = line.split(QLatin1Char(','));
        if (parts.size() != 2)
            continue;
        FrameStamp stamp;
        stamp.index = parts.at(0).toInt();
        stamp.milliseconds = parts.at(1).toLongLong();
        timeline.push_back(stamp);
    }
    if (timeline.empty()) {
        qCritical("时间戳文件为空");
        return 1;
    }
    if (timeline.front().milliseconds > 0)
        timeline.front().milliseconds = 0;

    const int fps = 8;
    const qint64 frameDurationMs = 1000 / fps;
    const qint64 totalDurationMs = timeline.back().milliseconds + 1500;
    const int outputFrames = int(totalDurationMs / frameDurationMs) + 1;

    QMediaFormat format;
    format.setFileFormat(QMediaFormat::MPEG4);
    format.setVideoCodec(QMediaFormat::VideoCodec::H264);

    QMediaRecorder recorder;
    recorder.setMediaFormat(format);
    recorder.setQuality(QMediaRecorder::HighQuality);
    recorder.setOutputLocation(QUrl::fromLocalFile(outputFile));
    QObject::connect(&recorder, &QMediaRecorder::errorChanged, [&recorder] {
        if (recorder.error() != QMediaRecorder::NoError)
            qWarning("MediaRecorder 错误：%s", qPrintable(recorder.errorString()));
    });

    QVideoFrameFormat frameFormat(QSize(1600, 1200), QVideoFrameFormat::Format_RGBA8888);
    frameFormat.setStreamFrameRate(fps);
    QVideoFrameInput input(frameFormat);
    QMediaCaptureSession session;
    session.setRecorder(&recorder);
    session.setVideoFrameInput(&input);

    QImage currentImage;
    int currentSourceIndex = -1;
    int nextOutputIndex = 0;
    int framesSent = 0;
    int readyCount = 0;
    bool hasPending = false;
    QVideoFrame pendingFrame;

    const auto sourceIndexAt = [&](int outputIndex) {
        const qint64 targetMs = qint64(outputIndex) * frameDurationMs;
        int sourceIndex = timeline.front().index;
        for (const FrameStamp &stamp : timeline) {
            if (stamp.milliseconds <= targetMs)
                sourceIndex = stamp.index;
            else
                break;
        }
        return sourceIndex;
    };

    const auto pumpFrames = [&] {
        while (nextOutputIndex < outputFrames) {
            if (!hasPending) {
                const qint64 targetMs = qint64(nextOutputIndex) * frameDurationMs;
                const int sourceIndex = sourceIndexAt(nextOutputIndex);
                if (sourceIndex != currentSourceIndex) {
                    const QString path = frameDir
                        + QStringLiteral("/frame_%1.png").arg(sourceIndex, 5, 10, QLatin1Char('0'));
                    QImage loaded(path);
                    if (loaded.isNull()) {
                        qCritical("无法读取演示帧：%s", qPrintable(path));
                        return false;
                    }
                    currentImage = loaded.convertToFormat(QImage::Format_RGBA8888);
                    currentSourceIndex = sourceIndex;
                }
                pendingFrame = QVideoFrame(currentImage);
                pendingFrame.setStartTime(targetMs * 1000);
                pendingFrame.setEndTime((targetMs + frameDurationMs) * 1000);
                hasPending = true;
            }
            if (!input.sendVideoFrame(pendingFrame))
                return true;
            hasPending = false;
            ++nextOutputIndex;
            ++framesSent;
            if (framesSent % 50 == 0)
                qInfo("已发送 %d / %d 帧", framesSent, outputFrames);
        }
        return true;
    };

    QObject::connect(&input, &QVideoFrameInput::readyToSendVideoFrame, &app, [&] {
        ++readyCount;
        pumpFrames();
    });

    recorder.record();
    if (!waitUntil([&] { return recorder.recorderState() == QMediaRecorder::RecordingState; }, 5000)
        || recorder.error() != QMediaRecorder::NoError) {
        qCritical("无法开始录制：%s", qPrintable(recorder.errorString()));
        return 1;
    }

    // Qt 6.11 FFmpeg 后端：有效格式的 QVideoFrameInput 在编码器初始化完成后
    // 不会主动刷新 canPushFrame，先暂停再恢复一次以触发 encoderUpdated。
    QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
    recorder.pause();
    QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
    recorder.record();
    waitUntil([&] { return recorder.recorderState() == QMediaRecorder::RecordingState; }, 3000);

    QElapsedTimer encodeWait;
    encodeWait.start();
    while (nextOutputIndex < outputFrames && encodeWait.elapsed() < 180000
           && recorder.error() == QMediaRecorder::NoError) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        QThread::msleep(2);
    }
    if (nextOutputIndex < outputFrames) {
        qCritical("发送视频帧超时：%d / %d（ready 信号 %d 次，%s）", framesSent, outputFrames,
                  readyCount, qPrintable(recorder.errorString()));
        recorder.stop();
        return 1;
    }
    qInfo("readyToSendVideoFrame 触发 %d 次", readyCount);

    QThread::msleep(500);
    QCoreApplication::processEvents();
    recorder.stop();
    waitUntil([&] { return recorder.recorderState() == QMediaRecorder::StoppedState; }, 10000);
    QCoreApplication::processEvents();

    if (recorder.error() != QMediaRecorder::NoError) {
        qCritical("录制失败：%s", qPrintable(recorder.errorString()));
        return 1;
    }
    const QFileInfo info(outputFile);
    if (!info.exists() || info.size() < 1000) {
        qCritical("输出视频未生成或过小：%s", qPrintable(outputFile));
        return 1;
    }
    qInfo().noquote() << QStringLiteral("视频生成完成：%1（%2 字节，%3 帧 @ %4 fps，时长约 %5 秒）")
                             .arg(outputFile)
                             .arg(info.size())
                             .arg(framesSent)
                             .arg(fps)
                             .arg(totalDurationMs / 1000.0, 0, 'f', 1);
    return 0;
}
