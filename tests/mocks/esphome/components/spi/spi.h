#pragma once
namespace esphome {
namespace spi {
enum BitOrder { BIT_ORDER_MSB_FIRST };
enum ClockPolarity { CLOCK_POLARITY_LOW };
enum ClockPhase { CLOCK_PHASE_LEADING };
enum DataRate { DATA_RATE_1MHZ };
template<BitOrder, ClockPolarity, ClockPhase, DataRate>
class SPIDevice {};
}  // namespace spi
}  // namespace esphome
