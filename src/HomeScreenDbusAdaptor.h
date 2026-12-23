#ifndef HOMESCREENDBUSADAPTOR_H
#define HOMESCREENDBUSADAPTOR_H

#include <QMutex>
#include <QObject>
#include <QString>

class HomeScreenDbusThread;

class HomeScreenDbusService : public QObject
{
    Q_OBJECT
public:
    explicit HomeScreenDbusService(QObject *parent = 0);
    ~HomeScreenDbusService();

    bool registerOnBus();
    bool registerWithAppManager();

    bool darkMode() const;
    void setDarkMode(bool darkMode);

    bool audioEnabled() const;
    QString audioSource() const;
    QString audioName() const;

    void handleAudioSourceFromBus(bool isEnable, const QString &source, const QString &name);

signals:
    void sendDarkMode(bool is_dark);
    void notifyCurrentScreenChanged(uint screen_id);
    void audioSourceChanged(bool isEnable, const QString &source_audio, const QString &name_played);

private:
    mutable QMutex m_mutex;
    bool m_darkMode;
    bool m_audioEnabled;
    QString m_audioSource;
    QString m_audioName;
    bool m_registered;
    HomeScreenDbusThread *m_thread;
};

#endif // HOMESCREENDBUSADAPTOR_H
