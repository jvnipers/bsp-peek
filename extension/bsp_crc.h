#ifndef _INCLUDE_BSPPEEK_BSP_CRC_H_
#define _INCLUDE_BSPPEEK_BSP_CRC_H_

#include "tier1/checksum_crc.h"

#include <cstddef>
#include <cstdint>

namespace BSPUtil
{
	class Crc
	{
	public:
		Crc()
		{
			CRC32_Init(&m_crc);
		}

		void Add(const void *p, size_t n)
		{
			CRC32_ProcessBuffer(&m_crc, p, (int)n);
		}

		uint32_t Value() const
		{
			CRC32_t crc = m_crc;
			CRC32_Final(&crc);
			return (uint32_t)crc;
		}

	private:
		CRC32_t m_crc;
	};
} // namespace BSPUtil

#endif
