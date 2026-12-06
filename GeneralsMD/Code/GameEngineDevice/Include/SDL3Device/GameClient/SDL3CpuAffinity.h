/*
**	Command & Conquer Generals(tm)
**	Copyright 2026 The Generals Ubuntu Touch port contributors
**
**	This program is free software: you can redistribute it and/or modify
**	it under the terms of the GNU General Public License as published by
**	the Free Software Foundation, either version 3 of the License, or
**	(at your option) any later version.
**
**	This program is distributed in the hope that it will be useful,
**	but WITHOUT ANY WARRANTY; without even the implied warranty of
**	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
**	GNU General Public License for more details.
**
**	You should have received a copy of the GNU General Public License
**	along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

// TheSuperHackers @performance ubuntu-touch 05/12/2026 Fast-core preference for big.LITTLE phones.
//
// The game is limited by two threads: the main thread (logic and render submission) and the
// renderer's GL thread. On a phone SoC with fast and slow cores (e.g. 2x Cortex-A76 + 6x Cortex-A55)
// Android steers such threads to the fast cores through its "top-app" scheduler groups; a plain
// Linux phone shell does not, and both threads were found on the slow cores most of the time,
// capping a skirmish at about 25 fps where the fast cores hold the 30 fps limit.
//
// Update() finds the fast cores from /sys (cpu_capacity) and keeps the main thread and the busiest
// other thread of the process on them. CPUs with equal capacity (desktops) are left alone.
// GGC_BIG_CORES=0 disables it.

#pragma once

namespace GgcCpuAffinity
{
	/// Call from the main thread every frame; it only does work every couple of seconds.
	void Update();
}
