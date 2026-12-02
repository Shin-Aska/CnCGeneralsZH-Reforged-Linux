// Passive readers for withdrawn mode snapshots. No allocation or world mutation is permitted.
#pragma once
#include "Common/Errors.h"
#include "Common/Xfer.h"

class RetiredModeXfer
{
public:
	explicit RetiredModeXfer(Xfer *xfer) : m_xfer(xfer) {}
	void integer(Int expected = 0, Bool require = TRUE)
	{
		Int value = expected;
		m_xfer->xferInt(&value);
		if (require && m_xfer->getXferMode() == XFER_LOAD && value != expected) reject();
	}
	void number(UnsignedInt expected = 0)
	{
		UnsignedInt value = expected;
		m_xfer->xferUnsignedInt(&value);
		if (m_xfer->getXferMode() == XFER_LOAD && value != expected) reject();
	}
	void real()
	{
		Real value = 0.0f;
		m_xfer->xferReal(&value);
		if (m_xfer->getXferMode() == XFER_LOAD && value != 0.0f) reject();
	}
	void object()
	{
		ObjectID value = INVALID_ID;
		m_xfer->xferObjectID(&value);
		if (m_xfer->getXferMode() == XFER_LOAD && value != INVALID_ID) reject();
	}
	void boolean(Bool expected = FALSE, Bool require = FALSE)
	{
		Bool value = expected;
		m_xfer->xferBool(&value);
		if (require && m_xfer->getXferMode() == XFER_LOAD && value != expected) reject();
	}
	// A nonempty vector belongs to a removed mode. Refuse at its size, before allocating or reading it.
	void empty() { number(); }
private:
	static void reject() { throw ERROR_UNSUPPORTED_CONTENT; }
	Xfer *m_xfer;
};
