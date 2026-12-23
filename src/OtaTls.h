#pragma once

#include <QNetworkRequest>
#include <QUrl>

class QNetworkAccessManager;

QNetworkRequest otaHttpsRequest(const QUrl &url);
void configureOtaTls(QNetworkAccessManager &network);
