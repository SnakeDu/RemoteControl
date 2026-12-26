#pragma once

#include <QWidget>
#include <QString>
#include <QTimer>

class QLabel;

class ControlOverlay : public QWidget {
    Q_OBJECT
public:
    explicit ControlOverlay(QWidget* parent = nullptr);
    ~ControlOverlay() override;

    void showForController(const QString& controllerName, int durationMs = 10000);
    void hideOverlay();

signals:
    void disconnectClicked();

private slots:
    void onTimeout();

private:
    void buildUi();

    QLabel* m_messageLabel = nullptr;
    QTimer* m_hideTimer = nullptr;
    QString m_controllerName;
};
