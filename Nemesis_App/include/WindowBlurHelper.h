#pragma once

#include <memory>
#include <QObject>
#include <QPointer>
#include <QWindow>

class WindowBlurHelper : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool blurActive READ isBlurActive NOTIFY blurActiveChanged)

public:
    explicit WindowBlurHelper(QObject* parent = nullptr);
    ~WindowBlurHelper() override;

    bool isBlurActive() const;

    Q_INVOKABLE void updateBlur(QWindow* window,
                                qreal bg_x,
                                qreal bg_y,
                                qreal bg_width,
                                qreal bg_height,
                                qreal bg_radius,
                                bool enabled);

signals:
    void blurActiveChanged();

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void setBlurActive(bool active);
    void trackWindow(QWindow* window);
    void applyBlur(bool force_refresh);

    struct Impl;
    std::unique_ptr<Impl> impl;
    QPointer<QWindow> tracked_window;
    qreal last_x      = 0.0;
    qreal last_y      = 0.0;
    qreal last_width  = 0.0;
    qreal last_height = 0.0;
    qreal last_radius = 0.0;
    bool last_enabled = false;
    bool blur_active  = false;
};
