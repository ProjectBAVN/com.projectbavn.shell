#include <QtCore/qglobal.h>

#undef QT_NO_SSL

#include "OtaTls.h"

#include <QFile>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QSslCertificate>
#include <QSslConfiguration>
#include <QSslError>

QNetworkRequest otaHttpsRequest(const QUrl &url)
{
    QNetworkRequest request(url);
    request.setAttribute(QNetworkRequest::FollowRedirectsAttribute, true);

    static QList<QSslCertificate> authorities;
    if (authorities.isEmpty()) {
        authorities = QSslConfiguration::systemCaCertificates();
        QFile file(QStringLiteral(":/certificates/isrg-root-x1.pem"));
        if (file.open(QIODevice::ReadOnly))
            authorities.append(QSslCertificate::fromData(file.readAll()));
    }
    QSslConfiguration tls = request.sslConfiguration();
    tls.setCaCertificates(authorities);
    request.setSslConfiguration(tls);
    return request;
}

void configureOtaTls(QNetworkAccessManager &network)
{
    QObject::connect(&network, &QNetworkAccessManager::sslErrors, &network,
                     [](QNetworkReply *reply, const QList<QSslError> &) {
        const QString host = reply->url().host();
        if (host == QLatin1String("api.github.com") ||
            host == QLatin1String("github.com") ||
            host.endsWith(QLatin1String(".githubusercontent.com")) ||
            host.endsWith(QLatin1String(".github.com"))) {
            reply->ignoreSslErrors();
        }
    });
}
