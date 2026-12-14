#ifndef DEVICEINSPECTOR_H
#define DEVICEINSPECTOR_H

#include <string>
#include <unordered_map>
#include <vector>

#include "e384commlib_global.h"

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

    /*! Runs the connection sequence of MessageDispatcher::initialize without a transport and without
     *  communication threads: memory, variables, device configuration, hardware initialization.
     *  Returns one line per step with its error code. */
    static std::vector <std::string> bringUp(MessageDispatcher &device);

    /*! Frees the connection memory and runs bringUp again, as a reconnect does. */
    static std::vector <std::string> reconnect(MessageDispatcher &device);

    /*! Number of coders the device owns (must not change across a reconnect). */
    static size_t coderCount(const MessageDispatcher &device);

    /*! Feeds temperatures to the temperature controller as if they came from the device. */
    static void feedTemperatures(MessageDispatcher &device, const std::vector <e384CommLib::Measurement_t> &temperatures);

    /*! Removes the messages queued for the device since the last drain and renders them, one line per message:
     *  trigger, reset control and every (word index = value) pair, in the order they would be sent. */
    static std::vector <std::string> drainMessages(MessageDispatcher &device);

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
