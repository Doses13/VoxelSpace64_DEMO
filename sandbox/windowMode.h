#pragma once
#include <Windows.h>

struct Fullscreen
{
	WINDOWPLACEMENT placement{sizeof(WINDOWPLACEMENT)};
	LONG_PTR style=0;
	bool active=false;
	void Toggle(HWND hwnd)
	{
		constexpr UINT flags=SWP_FRAMECHANGED|SWP_NOOWNERZORDER|SWP_NOZORDER|SWP_NOACTIVATE;
		if (!active)
		{
			MONITORINFO screen{sizeof(MONITORINFO)};
			if(!GetWindowPlacement(hwnd,&placement) ||
			   !GetMonitorInfoW(MonitorFromWindow(hwnd,MONITOR_DEFAULTTONEAREST),&screen)) return;
			if (!IsWindowVisible(hwnd)) placement.showCmd=SW_HIDE;
			style=GetWindowLongPtrW(hwnd,GWL_STYLE);
			if (IsZoomed(hwnd)) ShowWindow(hwnd,SW_RESTORE);
			SetWindowLongPtrW(hwnd,GWL_STYLE,(style&~(WS_OVERLAPPEDWINDOW|WS_MAXIMIZE))|WS_POPUP);
			const auto& r=screen.rcMonitor;
			if (SetWindowPos(hwnd,nullptr,r.left,r.top,r.right-r.left,r.bottom-r.top,flags))
			{
				active=true;
				return;
			}
		}
		SetWindowLongPtrW(hwnd,GWL_STYLE,style);
		SetWindowPlacement(hwnd,&placement);
		SetWindowPos(hwnd,nullptr,0,0,0,0,flags|SWP_NOMOVE|SWP_NOSIZE);
		active=false;
	}
};
