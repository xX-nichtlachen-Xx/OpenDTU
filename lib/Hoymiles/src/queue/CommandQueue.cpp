// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * Copyright (C) 2024-2026 Thomas Basler and others
 */
#include "CommandQueue.h"
#include "../inverters/InverterAbstract.h"
#include <algorithm>

void CommandQueue::insertAfterFront(const std::vector<std::shared_ptr<CommandAbstract>>& cmds)
{
    std::lock_guard<std::mutex> lock(_mutex);

    const auto pos = _queue.empty() ? _queue.begin() : _queue.begin() + 1;
    _queue.insert(pos, cmds.begin(), cmds.end());
}

void CommandQueue::removeAllEntriesForInverter(InverterAbstract* inv)
{
    std::lock_guard<std::mutex> lock(_mutex);

    auto it = std::remove_if(_queue.begin(), _queue.end(),
        [&](const auto& v) { return v->getTargetAddress() == inv->serial(); });
    _queue.erase(it, _queue.end());
}

void CommandQueue::removeDuplicatedEntries(std::shared_ptr<CommandAbstract> cmd)
{
    std::lock_guard<std::mutex> lock(_mutex);

    auto it = std::remove_if(_queue.begin() + 1, _queue.end(),
        [&](const auto& v) {
            return cmd->areSameParameter(v.get())
                && cmd.get()->getQueueInsertType() == QueueInsertType::RemoveOldest;
        });
    _queue.erase(it, _queue.end());
}

void CommandQueue::replaceEntries(std::shared_ptr<CommandAbstract> cmd)
{
    std::lock_guard<std::mutex> lock(_mutex);

    std::replace_if(_queue.begin() + 1, _queue.end(),
        [&](const auto& v) {
            return cmd.get()->getQueueInsertType() == QueueInsertType::ReplaceExistent
                && cmd->areSameParameter(v.get());
            },
        cmd
    );
}

uint8_t CommandQueue::countSimilarCommands(std::shared_ptr<CommandAbstract> cmd)
{
    std::lock_guard<std::mutex> lock(_mutex);

    return std::count_if(_queue.begin(), _queue.end(),
        [&](const auto& v) {
            return cmd->areSameParameter(v.get());
        });
}

bool CommandQueue::hasFirmwareUpdateCommands(InverterAbstract* inv)
{
    std::lock_guard<std::mutex> lock(_mutex);

    return std::any_of(_queue.begin(), _queue.end(),
        [&](const auto& v) { return v->isFirmwareDataCommand() && v->getTargetAddress() == inv->serial(); });
}

void CommandQueue::removeFirmwareUpdateCommands(InverterAbstract* inv)
{
    std::lock_guard<std::mutex> lock(_mutex);

    auto it = std::remove_if(_queue.begin(), _queue.end(),
        [&](const auto& v) { return v->isFirmwareDataCommand() && v->getTargetAddress() == inv->serial(); });
    _queue.erase(it, _queue.end());
}
