#include "src/master_fsm.h"
#include "src/scheduler.h"
#include "src/spi_bus.h"
#include "src/spi_transaction.h"

CaptureLog OBC_LOG;

namespace
{
struct ChannelFixture
{
    uint32_t bytes;
    uint32_t readCycle;
};

// Expected observations only. The production scheduler decides every READ.
constexpr ChannelFixture FIXTURE[4][4] = {
    {{0, 0},   {63, 3},  {128, 1}, {528, 1}},
    {{128, 1}, {0, 0},   {257, 1}, {127, 3}},
    {{255, 1}, {128, 1}, {0, 0},   {1, 3}},
    {{95, 3},  {384, 1}, {128, 1}, {0, 0}},
};
constexpr uint32_t EXPECTED_READS[] = {8, 0, 4, 0};
constexpr uint32_t EXPECTED_BYTES[] = {1936, 0, 286, 0};
constexpr uint32_t EXPECTED_TOTAL = 2222;
constexpr uint32_t TEST_CYCLES = 4;
constexpr uint32_t CHANNEL_COUNT = NUM_SLAVES * CHANNELS_PER_SLAVE;
constexpr uint32_t STATUS_ATTEMPTS = 3;

static_assert(OPERATING_MODE == OperatingMode::Capture,
              "The test build must enable all physical SPI chip selects.");
static_assert(NUM_SLAVES == 4 && CHANNELS_PER_SLAVE == 4, "Use the four-slave fixture.");
static_assert(SPI_CLOCK_HZ == 1000000 && RESPONSE_WAIT_US == 50, "Use the bench timing.");

uint8_t payload[528];
uint32_t verifiedBytes[NUM_SLAVES][CHANNELS_PER_SLAVE] = {};
uint32_t cyclePolls = 0;
uint32_t cycleReads = 0;
uint32_t cycleBytes = 0;
uint32_t totalPolls = 0;
uint32_t totalReads = 0;
uint32_t totalBytes = 0;
bool finished = false;

bool verifyStatus(uint8_t slave, uint8_t channel, uint32_t &occupancy)
{
    const uint32_t index = slave * CHANNELS_PER_SLAVE + channel;
    const uint32_t cycle = getCycleNumber();
    if (cyclePolls >= CHANNEL_COUNT || index != cyclePolls++)
    {
        Serial.printf("FAIL: unexpected poll order at FPGA %u channel %u\n", slave, channel);
        return false;
    }

    for (uint32_t attempt = 0; attempt < STATUS_ATTEMPTS; ++attempt)
    {
        if (!spiReadStatus(slave, channel, RESPONSE_WAIT_US, occupancy))
            continue;

        const ChannelFixture &fixture = FIXTURE[slave][channel];
        const uint32_t expected = cycle <= fixture.readCycle ? fixture.bytes : 0;
        if (occupancy != expected)
        {
            Serial.printf("FAIL: cycle %u FPGA %u channel %u occupancy %u, expected %u\n",
                          unsigned(cycle), slave, channel, unsigned(occupancy), unsigned(expected));
            return false;
        }

        ++totalPolls;
        return true;
    }

    Serial.printf("FAIL: cycle %u FPGA %u channel %u STATUS after %u attempts\n",
                  unsigned(cycle), slave, channel, unsigned(STATUS_ATTEMPTS));
    return false;
}

bool verifyRead(uint8_t slave, uint8_t channel, uint32_t requested, uint32_t &received)
{
    received = 0;
    const ChannelFixture &fixture = FIXTURE[slave][channel];
    const uint32_t cycle = getCycleNumber();
    if (fixture.bytes == 0 || fixture.readCycle != cycle || requested != fixture.bytes ||
        verifiedBytes[slave][channel] != 0 || requested > sizeof(payload))
    {
        Serial.printf("FAIL: unexpected READ in cycle %u, FPGA %u channel %u length %u\n",
                      unsigned(cycle), slave, channel, unsigned(requested));
        return false;
    }

    if (!spiReadPayload(slave, channel, requested, payload, sizeof(payload),
                        RESPONSE_WAIT_US, received) || received != requested)
    {
        Serial.printf("FAIL: incomplete READ from FPGA %u channel %u\n", slave, channel);
        return false;
    }

    for (uint32_t i = 0; i < received; ++i)
    {
        const uint8_t expected = static_cast<uint8_t>(i ^ (i >> 8) ^ (i >> 16) ^
                                                     (i >> 24) ^ (slave * 61u + channel * 17u));
        if (payload[i] != expected)
        {
            Serial.printf("FAIL: FPGA %u channel %u byte %u expected %02X received %02X\n",
                          slave, channel, unsigned(i), unsigned(expected), unsigned(payload[i]));
            return false;
        }
    }

    verifiedBytes[slave][channel] = received;
    ++cycleReads;
    cycleBytes += received;
    return true;
}

void summarizeCycle()
{
    const uint32_t cycle = getCycleNumber();
    Serial.printf("Cycle %u: STATUS %u/16, READs %u, payload %u bytes\n",
                  unsigned(cycle), unsigned(cyclePolls), unsigned(cycleReads), unsigned(cycleBytes));

    if (cyclePolls != CHANNEL_COUNT || cycleReads != EXPECTED_READS[cycle - 1] ||
        cycleBytes != EXPECTED_BYTES[cycle - 1])
    {
        Serial.println("FAIL: cycle totals differ from the fixture");
        finished = true;
        return;
    }

    totalReads += cycleReads;
    totalBytes += cycleBytes;
    cyclePolls = cycleReads = cycleBytes = 0;
    if (cycle != TEST_CYCLES)
        return;

    finished = true;
    for (uint8_t slave = 0; slave < NUM_SLAVES; ++slave)
    {
        for (uint8_t channel = 0; channel < CHANNELS_PER_SLAVE; ++channel)
        {
            const ChannelStatus &status = channels[slave][channel];
            if (!status.statusValid || status.currentOccupancy != 0 ||
                status.totalReceivedBytes != FIXTURE[slave][channel].bytes ||
                verifiedBytes[slave][channel] != FIXTURE[slave][channel].bytes)
            {
                Serial.printf("FAIL: final accounting for FPGA %u channel %u\n", slave, channel);
                return;
            }
        }
    }

    if (totalPolls != TEST_CYCLES * CHANNEL_COUNT || totalReads != 12 ||
        totalBytes != EXPECTED_TOTAL)
    {
        Serial.println("FAIL: total polls, records or bytes differ from the fixture");
        return;
    }
    Serial.println("PASS: 64 STATUS polls, 12 complete READs, 2222 payload bytes, 16 empty channels");
}
}

void setup()
{
    Serial.setTxBufferSize(0);
    Serial.begin(UART_BAUD, SERIAL_8N1);
    Serial.setDebugOutput(false);
    Serial.println("Four-slave SPI test: production FSM and scheduler");
    if (!initializeSPIBus(SPI_PINS))
    {
        Serial.println("FAIL: SPI initialization failed");
        finished = true;
        return;
    }
    initializeScheduler();
    configureSchedulerTransport(verifyStatus, verifyRead, false);
    initializeMasterFSM();
}

void loop()
{
    if (finished)
    {
        delay(1000);
        return;
    }

    const auto before = getMasterState();
    runMasterFSM();
    if (getMasterState() == MasterState::ERROR)
    {
        Serial.println("FAIL: master FSM stopped");
        finished = true;
    }
    else if (before == MasterState::CYCLE_COMPLETE)
    {
        summarizeCycle();
        delay(1);
    }
}
