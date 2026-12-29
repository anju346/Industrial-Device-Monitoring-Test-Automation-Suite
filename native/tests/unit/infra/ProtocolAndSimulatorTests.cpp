#include <gtest/gtest.h>

#include <cmath>
#include <string>

#include "idms/infra/protocols/DeviceStackRegistry.h"
#include "idms/infra/protocols/PollingStrategies.h"
#include "idms/infra/protocols/WinsockTcpClient.h"

namespace {

using namespace idms::domain;
using namespace idms::infra;

TEST(ProtocolAndSimulatorTests, ParsesValidAndInvalidTcpEndpoints) {
    std::string host;
    std::uint16_t port = 0U;
    EXPECT_TRUE(WinsockTcpClient::ParseEndpoint("127.0.0.1:502", host, port));
    EXPECT_EQ(host, "127.0.0.1");
    EXPECT_EQ(port, 502U);

    EXPECT_FALSE(WinsockTcpClient::ParseEndpoint("invalid_endpoint", host, port));
    EXPECT_FALSE(WinsockTcpClient::ParseEndpoint("host:99999", host, port));
    EXPECT_FALSE(WinsockTcpClient::ParseEndpoint(":502", host, port));
}

TEST(ProtocolAndSimulatorTests, PollingStrategiesAdjustIntervalsByStateAndErrors) {
    auto adaptive = PollingStrategyFactory::Create("ADAPTIVE");
    EXPECT_EQ(adaptive->ComputeNextIntervalMs(1000, DeviceStatus::Online, 0), 1000);
    EXPECT_EQ(adaptive->ComputeNextIntervalMs(1000, DeviceStatus::Warning, 0), 500);
    EXPECT_EQ(adaptive->ComputeNextIntervalMs(1000, DeviceStatus::Fault, 0), 250);
    EXPECT_GT(adaptive->ComputeNextIntervalMs(1000, DeviceStatus::Online, 2), 1000);

    auto burst = PollingStrategyFactory::Create("BURST");
    EXPECT_LE(burst->ComputeNextIntervalMs(1000, DeviceStatus::Online, 0), 250);
}

TEST(ProtocolAndSimulatorTests, AbstractFactoriesCreateMatchingModbusScpiPlcStacks) {
    DeviceFactory factory(DeviceStackRegistry::CreateDefault());
    const ProtocolType types[] = {
        ProtocolType::ModbusTcp,
        ProtocolType::ScpiTcp,
        ProtocolType::AnalogPlc
    };

    for (std::size_t i = 0U; i < 3U; ++i) {
        Device dev;
        dev.deviceId = "DEV-TEST-" + std::to_string(i);
        dev.protocolType = types[i];
        dev.isSimulated = true;

        auto stackRes = factory.CreateRuntimeStack(dev);
        ASSERT_TRUE(stackRes.IsOk());
        DeviceRuntimeStack stack = stackRes.TakeValue();
        ASSERT_NE(stack.protocol, nullptr);
        ASSERT_NE(stack.parser, nullptr);
        ASSERT_NE(stack.simulator, nullptr);
        EXPECT_EQ(stack.protocol->GetProtocolType(), types[i]);
        EXPECT_EQ(stack.parser->GetProtocolType(), types[i]);

        ASSERT_TRUE(stack.protocol->Connect(dev).IsOk());
        auto frameRes = stack.protocol->ReadRawFrame();
        ASSERT_TRUE(frameRes.IsOk());
        auto parsedRes = stack.parser->Parse(frameRes.Value());
        ASSERT_TRUE(parsedRes.IsOk());
        EXPECT_FALSE(parsedRes.Value().empty());
    }
}

TEST(ProtocolAndSimulatorTests, RejectsCrossProtocolFrameParsing) {
    DeviceStackRegistry registry = DeviceStackRegistry::CreateDefault();
    auto modbusFactory = registry.GetFactory(ProtocolType::ModbusTcp);
    auto scpiFactory = registry.GetFactory(ProtocolType::ScpiTcp);
    ASSERT_NE(modbusFactory, nullptr);
    ASSERT_NE(scpiFactory, nullptr);

    auto sim = scpiFactory->CreateSimulator();
    Device dev;
    dev.deviceId = "DEV-PSU";
    dev.protocolType = ProtocolType::ScpiTcp;
    ASSERT_TRUE(sim->Connect(dev).IsOk());

    auto frameRes = sim->ReadRawFrame();
    ASSERT_TRUE(frameRes.IsOk());

    auto modbusParser = modbusFactory->CreateParser();
    auto parsed = modbusParser->Parse(frameRes.Value());
    EXPECT_TRUE(parsed.IsError());
    EXPECT_EQ(parsed.GetError().code, idms::core::ErrorCode::ProtocolError);
}

TEST(ProtocolAndSimulatorTests, SimulatorSupportsSpikeFreezeTimeoutAndHardDisconnectFaults) {
    DeviceFactory factory(DeviceStackRegistry::CreateDefault());
    Device dev;
    dev.deviceId = "DEV-PLC-1";
    dev.protocolType = ProtocolType::AnalogPlc;
    dev.isSimulated = true;

    auto stack = factory.CreateRuntimeStack(dev).TakeValue();
    ASSERT_TRUE(stack.protocol->Connect(dev).IsOk());

    // Spike fault
    FaultInjectionSpec spike;
    spike.type = FaultInjectionType::Spike;
    spike.metricKey = "temperature_c";
    spike.magnitude = 100.0;
    spike.remainingPolls = 1;
    ASSERT_TRUE(stack.simulator->InjectFault(spike).IsOk());
    auto spikeFrame = stack.protocol->ReadRawFrame();
    ASSERT_TRUE(spikeFrame.IsOk());
    auto spikeSamples = stack.parser->Parse(spikeFrame.Value()).TakeValue();
    bool sawHighTemp = false;
    for (std::size_t i = 0U; i < spikeSamples.size(); ++i) {
        if (spikeSamples[i].metricKey == "temperature_c" && spikeSamples[i].value > 120.0) {
            sawHighTemp = true;
        }
    }
    EXPECT_TRUE(sawHighTemp);

    // Freeze flatline fault
    FaultInjectionSpec freeze;
    freeze.type = FaultInjectionType::FreezeFlatline;
    freeze.metricKey = "pressure_bar";
    ASSERT_TRUE(stack.simulator->InjectFault(freeze).IsOk());
    auto f1 = stack.parser->Parse(stack.protocol->ReadRawFrame().Value()).TakeValue();
    auto f2 = stack.parser->Parse(stack.protocol->ReadRawFrame().Value()).TakeValue();
    double p1 = 0.0, p2 = 0.0;
    for (std::size_t i = 0U; i < f1.size(); ++i) if (f1[i].metricKey == "pressure_bar") p1 = f1[i].value;
    for (std::size_t i = 0U; i < f2.size(); ++i) if (f2[i].metricKey == "pressure_bar") p2 = f2[i].value;
    EXPECT_DOUBLE_EQ(p1, p2);

    // Timeout fault
    FaultInjectionSpec timeout;
    timeout.type = FaultInjectionType::Timeout;
    timeout.remainingPolls = 1;
    ASSERT_TRUE(stack.simulator->InjectFault(timeout).IsOk());
    auto toRes = stack.protocol->ReadRawFrame();
    EXPECT_TRUE(toRes.IsError());
    EXPECT_EQ(toRes.GetError().code, idms::core::ErrorCode::Timeout);

    // Hard disconnect fault
    FaultInjectionSpec disc;
    disc.type = FaultInjectionType::HardDisconnect;
    ASSERT_TRUE(stack.simulator->InjectFault(disc).IsOk());
    auto discRes = stack.protocol->ReadRawFrame();
    EXPECT_TRUE(discRes.IsError());
    EXPECT_EQ(discRes.GetError().code, idms::core::ErrorCode::ConnectionFailed);
    EXPECT_FALSE(stack.protocol->IsConnected());

    // PowerCycle recovers simulator
    ASSERT_TRUE(stack.protocol->PowerCycle().IsOk());
    EXPECT_TRUE(stack.protocol->IsConnected());
}

}  // namespace
