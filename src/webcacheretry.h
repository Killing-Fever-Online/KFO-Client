#ifndef WEBCACHERETRY_H
#define WEBCACHERETRY_H

struct WebCacheRetryDecision
{
  bool retry = false;
  int retryDelayMs = 0;
  int failureCacheMs = 0;
};

class WebCacheRetryPolicy
{
public:
  static constexpr int MaxAttempts = 3;
  static constexpr int InitialRetryDelayMs = 500;
  static constexpr int TransientFailureCacheMs = 5000;
  static constexpr int PermanentFailureCacheMs = 10000;

  // completedAttempts is one-based and includes the attempt that just failed.
  static WebCacheRetryDecision decide(int completedAttempts, int httpStatus,
                                      int networkError, bool fileError);
};

#endif // WEBCACHERETRY_H
