#pragma once

#include "discovery/DiscoveredDevice.h"

#include <QByteArray>

#include <optional>

// Messages of the two search protocols. SADP can also activate devices or change their
// addresses; only its search request exists here, because this application never modifies devices.
namespace DiscoveryMessages {

QByteArray sadpInquiry();
QByteArray onvifProbe();

// Understands the answers of both protocols. Everything else, including the search requests
// of other programs, yields nullopt.
std::optional<DiscoveredDevice> parseReply(const QByteArray &data, const QHostAddress &sender);

} // namespace DiscoveryMessages
