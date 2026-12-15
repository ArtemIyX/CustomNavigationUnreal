// Created by Stalker7274

#pragma once

/** Work of one FCustomNavWorkerThread, done in units small enough to stop between two of them. */
class ICustomNavWork
{
public:
	virtual ~ICustomNavWork() = default;

	/** Runs the next unit on the worker thread. Returns false when there is nothing to do, so the thread may sleep. */
	[[nodiscard]] virtual bool RunNext() = 0;
};
