#include "Internal.h"

namespace Liminal
{
	namespace
	{
		bool     initialized = false;
		uint64_t timerStart  = 0;
	}

	const char* GetVersionString()
	{
		return "Liminal 0.1.0";
	}

	bool Initialize()
	{
		if (initialized)
		{
			return true;
		}

		if (!Platform::Init())
		{
			return false;
		}

		timerStart  = Platform::GetTimerValue();
		initialized = true;
		return true;
	}

	void Shutdown()
	{
		if (!initialized)
		{
			return;
		}

		Internal::ClearEvents();
		Internal::SetWatcher(nullptr, nullptr);
		Platform::Shutdown();
		initialized = false;
	}

	void PollEvents()
	{
		Platform::PumpEvents(0.0);
	}

	void WaitEvents(double _timeoutSeconds)
	{
		// 아직 꺼내지 않은 이벤트가 있으면 잠들지 않고 바로 돌아와야 함
		Platform::PumpEvents(Internal::HasEvents() ? 0.0 : _timeoutSeconds);
	}

	bool NextEvent(Event& _outEvent)
	{
		return Internal::PopEvent(_outEvent);
	}

	void SetEventWatcher(EventWatcher _watcher, void* _userData)
	{
		Internal::SetWatcher(_watcher, _userData);
	}

	double GetTime()
	{
		if (!initialized)
		{
			return 0.0;
		}

		const uint64_t elapsed = Platform::GetTimerValue() - timerStart;
		return static_cast<double>(elapsed) / static_cast<double>(Platform::GetTimerFrequency());
	}
}
