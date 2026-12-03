#ifndef DEVICEINSPECTOR_H
#define DEVICEINSPECTOR_H

#include <string>
#include <unordered_map>
#include <vector>

class MessageDispatcher;
class CommandCoder;

/*! \brief Test-only, read-only view of a constructed device.
 *
 *  snapshot() renders everything a device constructor sets (layout, ranges, filters, sampling, protocol and
 *  communication settings, compensation configuration and every coder's exact layout and scaling) as text,
 *  one fact per line, in a fixed order. Two devices built differently but equivalent have the same snapshot.
 *  MessageDispatcher and the coder classes declare it friend.
 */
class DeviceInspector {
public:
    static std::string snapshot(const MessageDispatcher &device);

private:
    using Lines = std::vector <std::string>;

    static std::string layout(const CommandCoder *coder);
    static void coder(Lines &lines, const std::string &name, const CommandCoder *coder);

    template <typename T>
    static void put(Lines &lines, const std::string &name, const T &value);

    template <typename T>
    static void put(Lines &lines, const std::string &name, const std::vector <T> &values);

    template <typename K, typename V>
    static void put(Lines &lines, const std::string &name, const std::unordered_map <K, V> &values);
};

#endif // DEVICEINSPECTOR_H
