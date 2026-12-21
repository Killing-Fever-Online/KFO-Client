#include "downloadscheduler.h"

DownloadScheduler::DownloadScheduler(int maxInFlight)
    : m_maxInFlight(qMax(1, maxInFlight))
{
}

void DownloadScheduler::enqueue(const QString &relativePath,
                                FetchPriority priority)
{
  m_queues[static_cast<int>(priority)].append(relativePath);
}

bool DownloadScheduler::removeFromQueue(const QString &relativePath)
{
  for (QList<QString> &queue : m_queues) {
    if (queue.removeOne(relativePath)) {
      return true;
    }
  }
  return false;
}

DownloadScheduler::SubscribeResult DownloadScheduler::subscribe(
    const WebCacheRequest &request, FetchPriority priority)
{
  SubscribeResult result;
  auto existing = m_transfers.find(request.relativePath);
  if (existing != m_transfers.end()) {
    Transfer &transfer = existing.value();
    if (priority < transfer.priority) {
      const FetchPriority previous = transfer.priority;
      transfer.priority = priority;
      if (transfer.state == State::Queued) {
        removeFromQueue(request.relativePath);
        enqueue(request.relativePath, priority);
      }
      result.promoted = previous != priority;
    }
    result.subscriptionId = ++m_nextSubscriptionId;
    transfer.subscribers.insert(result.subscriptionId);
    result.attemptId = transfer.request.attemptId;
    result.priority = transfer.priority;
    result.isNewTransfer = false;
    return result;
  }

  Transfer transfer;
  transfer.request = request;
  transfer.request.attemptId = ++m_nextAttemptId;
  transfer.priority = priority;
  transfer.state = State::Queued;
  result.subscriptionId = ++m_nextSubscriptionId;
  transfer.subscribers.insert(result.subscriptionId);

  result.attemptId = transfer.request.attemptId;
  result.priority = priority;
  result.isNewTransfer = true;
  m_transfers.insert(transfer.request.relativePath, transfer);
  enqueue(transfer.request.relativePath, priority);
  return result;
}

DownloadScheduler::ReleaseResult DownloadScheduler::release(
    const QString &relativePath, quint64 subscriptionId)
{
  ReleaseResult result;
  auto it = m_transfers.find(relativePath);
  if (it == m_transfers.end() || !it->subscribers.remove(subscriptionId)) {
    return result;
  }
  if (!it->subscribers.isEmpty()) {
    result.action = ReleaseResult::Action::Kept;
    return result;
  }

  const Transfer transfer = it.value();
  if (transfer.state == State::Queued) {
    removeFromQueue(relativePath);
    m_transfers.erase(it);
    result.action = ReleaseResult::Action::Removed;
    return result;
  }
  if (transfer.state == State::RetryWaiting) {
    m_transfers.erase(it);
    result.action = ReleaseResult::Action::Removed;
    return result;
  }

  // In-flight: stop counting it as pending, but keep the attempt registered in
  // m_inFlight so the worker's completion still frees the slot.
  m_transfers.erase(it);
  result.action = ReleaseResult::Action::AbortRequested;
  result.request = transfer.request;
  return result;
}

WebCacheRequest DownloadScheduler::takeNextReady()
{
  if (!hasCapacity()) {
    return {};
  }
  for (int index = static_cast<int>(FetchPriority::High);
       index <= static_cast<int>(FetchPriority::Low); ++index) {
    QList<QString> &queue = m_queues[index];
    while (!queue.isEmpty()) {
      const QString relativePath = queue.takeFirst();
      auto it = m_transfers.find(relativePath);
      if (it == m_transfers.end() || it->state != State::Queued) {
        continue;
      }
      Transfer &transfer = it.value();
      transfer.state = State::InFlight;
      m_inFlight.insert(transfer.request.attemptId, relativePath);
      return transfer.request;
    }
  }
  return {};
}

bool DownloadScheduler::hasCapacity() const
{
  return m_inFlight.size() < m_maxInFlight;
}

bool DownloadScheduler::isTracked(quint64 attemptId) const
{
  const auto flight = m_inFlight.constFind(attemptId);
  if (flight == m_inFlight.constEnd()) {
    return false;
  }
  const auto transfer = m_transfers.constFind(flight.value());
  return transfer != m_transfers.constEnd()
      && transfer.value().request.attemptId == attemptId
      && transfer.value().state == State::InFlight;
}

bool DownloadScheduler::contains(const QString &relativePath) const
{
  return m_transfers.contains(relativePath);
}

bool DownloadScheduler::stateOf(const QString &relativePath, State *state) const
{
  const auto it = m_transfers.constFind(relativePath);
  if (it == m_transfers.constEnd()) {
    return false;
  }
  if (state != nullptr) {
    *state = it.value().state;
  }
  return true;
}

int DownloadScheduler::pendingCount(const QString &excludedPrefix) const
{
  int count = 0;
  for (auto it = m_transfers.constBegin(); it != m_transfers.constEnd(); ++it) {
    if (excludedPrefix.isEmpty() || !it.key().startsWith(excludedPrefix)) {
      ++count;
    }
  }
  return count;
}

void DownloadScheduler::completeAttempt(quint64 attemptId)
{
  const auto flight = m_inFlight.constFind(attemptId);
  if (flight == m_inFlight.constEnd()) {
    return;
  }
  const QString relativePath = flight.value();
  m_inFlight.erase(flight);
  auto it = m_transfers.find(relativePath);
  if (it != m_transfers.end() && it->request.attemptId == attemptId) {
    m_transfers.erase(it);
  }
}

bool DownloadScheduler::beginRetryWait(quint64 attemptId)
{
  const auto flight = m_inFlight.constFind(attemptId);
  if (flight == m_inFlight.constEnd()) {
    return false;
  }
  const QString relativePath = flight.value();
  m_inFlight.erase(flight);
  auto it = m_transfers.find(relativePath);
  if (it == m_transfers.end() || it->request.attemptId != attemptId) {
    return false;
  }
  it->state = State::RetryWaiting;
  ++it->request.attempt;
  return true;
}

WebCacheRequest DownloadScheduler::makeReady(const QString &relativePath,
                                             quint64 failedAttemptId)
{
  auto it = m_transfers.find(relativePath);
  if (it == m_transfers.end()) {
    return {};
  }
  Transfer &transfer = it.value();
  if (transfer.state != State::RetryWaiting
      || transfer.request.attemptId != failedAttemptId) {
    return {};
  }
  transfer.request.attemptId = ++m_nextAttemptId;
  transfer.state = State::Queued;
  enqueue(relativePath, transfer.priority);
  return transfer.request;
}

QList<DownloadScheduler::RemovedTransfer> DownloadScheduler::removeTransfers(
    const std::function<bool(const WebCacheRequest &)> &predicate)
{
  QList<RemovedTransfer> removed;
  for (auto it = m_transfers.begin(); it != m_transfers.end();) {
    if (!predicate(it.value().request)) {
      ++it;
      continue;
    }
    const Transfer transfer = it.value();
    RemovedTransfer entry;
    entry.request = transfer.request;
    entry.wasInFlight = transfer.state == State::InFlight;
    if (entry.wasInFlight) {
      m_inFlight.remove(transfer.request.attemptId);
    }
    else if (transfer.state == State::Queued) {
      removeFromQueue(it.key());
    }
    it = m_transfers.erase(it);
    removed.append(entry);
  }
  return removed;
}

QList<DownloadScheduler::RemovedTransfer> DownloadScheduler::removeAllTransfers()
{
  return removeTransfers([](const WebCacheRequest &) { return true; });
}
