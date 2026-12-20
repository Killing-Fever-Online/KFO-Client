#include "webcacheretry.h"

#include <QNetworkReply>

WebCacheRetryDecision WebCacheRetryPolicy::decide(int completedAttempts,
                                                  int httpStatus,
                                                  int networkError,
                                                  bool fileError)
{
  if (completedAttempts <= 0) {
    return {};
  }

  if (!fileError && httpStatus == 200 && networkError == QNetworkReply::NoError) {
    return {};
  }

  const bool transientStatus = httpStatus == 408 || httpStatus == 429
      || (httpStatus >= 500 && httpStatus <= 599);
  const bool permanentStatus = httpStatus > 0 && httpStatus != 200
      && !transientStatus;
  const bool transient = !fileError
      && (transientStatus
          || (networkError != QNetworkReply::NoError && !permanentStatus));

  if (transient && completedAttempts < MaxAttempts) {
    return {true, InitialRetryDelayMs << (completedAttempts - 1), 0};
  }

  const int cacheMs = transient || fileError ? TransientFailureCacheMs
                                             : PermanentFailureCacheMs;
  return {false, 0, cacheMs};
}
