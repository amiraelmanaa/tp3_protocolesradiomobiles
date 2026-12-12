
#include "ns3/core-module.h"
#include "ns3/network-module.h"
#include "ns3/internet-module.h"
#include "ns3/mobility-module.h"
#include "ns3/lte-module.h"
#include "ns3/wifi-module.h"
#include "ns3/point-to-point-module.h"
#include "ns3/applications-module.h"
#include "ns3/flow-monitor-module.h"

#include <vector>
#include <algorithm>
#include <iomanip>
#include <cstdint>
#include <map>

using namespace ns3;


enum Policy
{
    B3,
    B5,
    B8
};

struct RxEvent
{
    double time;
    uint32_t bytes;
};

// ============================================================
// CLIENT UDP A DESTINATION DYNAMIQUE
// ============================================================

class DynamicUdpClient : public Application
{
public:
    void Setup(Ipv4Address lteAddress,
               Ipv4Address wifiAddress,
               uint16_t port,
               bool* wifiSelected,
               uint32_t packetSize,
               Time interval)
    {
        m_lteAddress = lteAddress;
        m_wifiAddress = wifiAddress;
        m_port = port;
        m_wifiSelected = wifiSelected;
        m_packetSize = packetSize;
        m_interval = interval;
    }

    uint64_t GetTxPackets() const
    {
        return m_txPackets;
    }

private:
    void StartApplication() override
    {
        m_running = true;

        m_socket = Socket::CreateSocket(
            GetNode(),
            UdpSocketFactory::GetTypeId());

        m_socket->Bind();

        SendPacket();
    }

    void StopApplication() override
    {
        m_running = false;

        if (m_sendEvent.IsPending())
        {
            Simulator::Cancel(m_sendEvent);
        }

        if (m_socket)
        {
            m_socket->Close();
        }
    }

    void SendPacket()
    {
        if (!m_running)
        {
            return;
        }

        Ptr<Packet> packet = Create<Packet>(m_packetSize);

        Ipv4Address destination =
            (*m_wifiSelected) ? m_wifiAddress : m_lteAddress;

        InetSocketAddress remote(destination, m_port);

        if (m_socket->SendTo(packet, 0, remote) >= 0)
        {
            m_txPackets++;
        }

        m_sendEvent = Simulator::Schedule(
            m_interval,
            &DynamicUdpClient::SendPacket,
            this);
    }

    Ptr<Socket> m_socket;

    Ipv4Address m_lteAddress;
    Ipv4Address m_wifiAddress;

    uint16_t m_port = 9000;
    bool* m_wifiSelected = nullptr;

    uint32_t m_packetSize = 1024;
    Time m_interval;

    bool m_running = false;
    EventId m_sendEvent;

    uint64_t m_txPackets = 0;
};

// ============================================================
// ENREGISTREMENT DES RECEPTIONS UDP
// ============================================================

void RecordUdpReception(
    std::vector<RxEvent>* events,
    uint64_t* rxPackets,
    Ptr<const Packet> packet,
    const Address& address)
{
    events->push_back({
        Simulator::Now().GetSeconds(),
        packet->GetSize()
    });

    (*rxPackets)++;
}

// ============================================================
// SURVEILLANCE DES POLITIQUES B3 ET B5
// Verification toutes les 500 ms
// ============================================================

void CheckPolicy(
    Ptr<Node> ue,
    Ptr<Node> ap,
    Policy policy,
    bool* wifiSelected,
    uint32_t* switchCount,
    double entryThreshold,
    double exitThreshold)
{
    if (policy == B8)
    {
        return;
    }

    double distance =
        ue->GetObject<MobilityModel>()->GetDistanceFrom(
            ap->GetObject<MobilityModel>());

    bool newState = *wifiSelected;

    if (policy == B3)
    {
        newState = (distance <= entryThreshold);
    }
    else if (policy == B5)
    {
        if (!(*wifiSelected) && distance <= entryThreshold)
        {
            newState = true;
        }
        else if (*wifiSelected && distance >= exitThreshold)
        {
            newState = false;
        }
    }

    if (newState != *wifiSelected)
    {
        *wifiSelected = newState;
        (*switchCount)++;

        std::cout << std::fixed << std::setprecision(2)
                  << "[" << Simulator::Now().GetSeconds()
                  << " s] Bascule vers "
                  << (newState ? "Wi-Fi" : "LTE")
                  << " | Distance = " << distance << " m"
                  << std::endl;
    }

    if (Simulator::Now() + MilliSeconds(500) < Seconds(44.5))
    {
        Simulator::Schedule(
            MilliSeconds(500),
            &CheckPolicy,
            ue,
            ap,
            policy,
            wifiSelected,
            switchCount,
            entryThreshold,
            exitThreshold);
    }
}

// ============================================================
// MESURE DES INTERRUPTIONS UDP
//
// Fenetre glissante : 100 ms
// Pas de mesure : 10 ms
// Seuil : 50 % du debit UDP nominal
//
// Les timestamps proviennent de PacketSink::Rx.
// ============================================================

struct InterruptionResults
{
    double totalDuration = 0.0;
    uint32_t episodes = 0;
    double maxDuration = 0.0;
};

InterruptionResults MeasureInterruptions(
    const std::vector<RxEvent>& events,
    double startTime,
    double endTime,
    double nominalRateMbps)
{
    InterruptionResults result;

    const double window = 0.100;
    const double step = 0.010;
    const double thresholdMbps = nominalRateMbps * 0.5;

    bool inInterruption = false;
    double currentDuration = 0.0;

    for (double t = startTime + window;
         t <= endTime;
         t += step)
    {
        uint64_t bytesInWindow = 0;

        for (const auto& event : events)
        {
            if (event.time > t - window && event.time <= t)
            {
                bytesInWindow += event.bytes;
            }
        }

        double throughputMbps =
            (bytesInWindow * 8.0) / (window * 1000000.0);

        bool belowThreshold =
            throughputMbps < thresholdMbps;

        if (belowThreshold)
        {
            if (!inInterruption)
            {
                inInterruption = true;
                currentDuration = 0.0;
                result.episodes++;
            }

            currentDuration += step;
            result.totalDuration += step;
        }
        else if (inInterruption)
        {
            result.maxDuration =
                std::max(result.maxDuration, currentDuration);

            inInterruption = false;
            currentDuration = 0.0;
        }
    }

    if (inInterruption)
    {
        result.maxDuration =
            std::max(result.maxDuration, currentDuration);
    }

    return result;
}

// ============================================================
// PROGRAMME PRINCIPAL
// ============================================================

int main(int argc, char* argv[])
{
    // --------------------------------------------------------
    // A. PARAMETRES
    // --------------------------------------------------------

    std::string policyName = "B3";

    uint32_t seed = 1;
    uint64_t run = 1;

    CommandLine cmd;

    cmd.AddValue("policy", "Politique : B3, B5 ou B8", policyName);
    cmd.AddValue("seed", "Graine aleatoire", seed);
    cmd.AddValue("run", "Numero du run", run);

    cmd.Parse(argc, argv);

    Policy policy;

    if (policyName == "B3")
    {
        policy = B3;
    }
    else if (policyName == "B5")
    {
        policy = B5;
    }
    else if (policyName == "B8")
    {
        policy = B8;
    }
    else
    {
        std::cerr
            << "Politique invalide. Choisir B3, B5 ou B8."
            << std::endl;
        return 1;
    }

    // Parametres communs
    const double simulationTime = 60.0;
    const double applicationStart = 1.0;
    const double applicationStop = 44.0;

    const double ueSpeed = 5.0;

    const uint32_t packetSize = 1024;
    const uint32_t packetIntervalUs = 4096;

    const double b3Threshold = 50.0;
    const double b5Entry = 40.0;
    const double b5Exit = 60.0;

    const double udpRateMbps =
        (packetSize * 8.0) / packetIntervalUs;

    const double tcpRateMbps = 1.0;

    bool wifiSelected = (policy == B8);
    uint32_t switchCount = 0;

    RngSeedManager::SetSeed(seed);
    RngSeedManager::SetRun(run);

    std::cout
        << "\n============================================"
        << "\n TP3 - B9 : COMPARAISON DES POLITIQUES"
        << "\n============================================"
        << "\nPolitique : " << policyName
        << "\nDuree : " << simulationTime << " s"
        << "\nPosition initiale UE : (50, 10, 1.5)"
        << "\nPosition AP : (100, 0, 3)"
        << "\nPosition eNodeB : (0, 0, 30)"
        << "\nVitesse UE : " << ueSpeed << " m/s"
        << "\nDebit UDP : " << udpRateMbps << " Mbps"
        << "\nDebit TCP : " << tcpRateMbps << " Mbps"
        << "\nSeed : " << seed
        << "\nRun : " << run
        << "\n============================================"
        << std::endl;

    // --------------------------------------------------------
    // B. CREATION DES NOEUDS
    // --------------------------------------------------------

    NodeContainer ueNodes;
    ueNodes.Create(1);

    NodeContainer enbNodes;
    enbNodes.Create(1);

    NodeContainer apNodes;
    apNodes.Create(1);

    NodeContainer remoteNodes;
    remoteNodes.Create(1);

    Ptr<Node> ue = ueNodes.Get(0);
    Ptr<Node> ap = apNodes.Get(0);
    Ptr<Node> remoteHost = remoteNodes.Get(0);

    // --------------------------------------------------------
    // C. LTE / EPC
    // --------------------------------------------------------

    Ptr<PointToPointEpcHelper> epc =
        CreateObject<PointToPointEpcHelper>();

    Ptr<LteHelper> lte =
        CreateObject<LteHelper>();

    lte->SetEpcHelper(epc);

    Ptr<Node> pgw = epc->GetPgwNode();

    InternetStackHelper internet;
    internet.Install(remoteNodes);

    // --------------------------------------------------------
    // D. LIEN PGW - REMOTE HOST
    // --------------------------------------------------------

    PointToPointHelper p2p;

    p2p.SetDeviceAttribute(
        "DataRate",
        StringValue("100Gbps"));

    p2p.SetDeviceAttribute(
        "Mtu",
        UintegerValue(1500));

    p2p.SetChannelAttribute(
        "Delay",
        StringValue("10ms"));

    NetDeviceContainer lteInternetDevices =
        p2p.Install(pgw, remoteHost);

    Ipv4AddressHelper ipv4;

    ipv4.SetBase("1.0.0.0", "255.0.0.0");

    Ipv4InterfaceContainer lteInternetInterfaces =
        ipv4.Assign(lteInternetDevices);

    Ipv4Address remoteLteAddress =
        lteInternetInterfaces.GetAddress(1);

    // --------------------------------------------------------
    // E. MOBILITE
    // --------------------------------------------------------

    MobilityHelper enbMobility;

    Ptr<ListPositionAllocator> enbPositions =
        CreateObject<ListPositionAllocator>();

    enbPositions->Add(Vector(0.0, 0.0, 30.0));

    enbMobility.SetPositionAllocator(enbPositions);
    enbMobility.SetMobilityModel(
        "ns3::ConstantPositionMobilityModel");
    enbMobility.Install(enbNodes);

    MobilityHelper apMobility;

    Ptr<ListPositionAllocator> apPositions =
        CreateObject<ListPositionAllocator>();

    apPositions->Add(Vector(100.0, 0.0, 3.0));

    apMobility.SetPositionAllocator(apPositions);
    apMobility.SetMobilityModel(
        "ns3::ConstantPositionMobilityModel");
    apMobility.Install(apNodes);

    MobilityHelper ueMobility;

    Ptr<ListPositionAllocator> uePositions =
        CreateObject<ListPositionAllocator>();

    uePositions->Add(Vector(50.0, 10.0, 1.5));

    ueMobility.SetPositionAllocator(uePositions);
    ueMobility.SetMobilityModel(
        "ns3::ConstantVelocityMobilityModel");
    ueMobility.Install(ueNodes);

    Ptr<ConstantVelocityMobilityModel> ueModel =
        ue->GetObject<ConstantVelocityMobilityModel>();

    ueModel->SetVelocity(Vector(ueSpeed, 0.0, 0.0));

    // --------------------------------------------------------
    // F. INSTALLATION LTE
    // --------------------------------------------------------

    internet.Install(ueNodes);

    NetDeviceContainer enbDevices =
        lte->InstallEnbDevice(enbNodes);

    NetDeviceContainer ueLteDevices =
        lte->InstallUeDevice(ueNodes);

    Ipv4InterfaceContainer ueLteInterfaces =
        epc->AssignUeIpv4Address(ueLteDevices);

    Ipv4StaticRoutingHelper routingHelper;

    Ptr<Ipv4StaticRouting> ueRouting =
        routingHelper.GetStaticRouting(
            ue->GetObject<Ipv4>());

    ueRouting->SetDefaultRoute(
        epc->GetUeDefaultGatewayAddress(),
        1);

    lte->Attach(
        ueLteDevices.Get(0),
        enbDevices.Get(0));

    // --------------------------------------------------------
    // G. INSTALLATION WI-FI
    // --------------------------------------------------------

    internet.Install(apNodes);

    YansWifiChannelHelper channel =
        YansWifiChannelHelper::Default();

    YansWifiPhyHelper phy;
    phy.SetChannel(channel.Create());

    WifiHelper wifi;

    wifi.SetStandard(WIFI_STANDARD_80211n);

    wifi.SetRemoteStationManager(
        "ns3::ConstantRateWifiManager",
        "DataMode",
        StringValue("HtMcs7"),
        "ControlMode",
        StringValue("HtMcs0"));

    Ssid ssid = Ssid("offload-ap");

    WifiMacHelper mac;

    mac.SetType(
        "ns3::StaWifiMac",
        "Ssid",
        SsidValue(ssid),
        "ActiveProbing",
        BooleanValue(false));

    NetDeviceContainer ueWifiDevices =
        wifi.Install(phy, mac, ueNodes);

    mac.SetType(
        "ns3::ApWifiMac",
        "Ssid",
        SsidValue(ssid));

    NetDeviceContainer apWifiDevices =
        wifi.Install(phy, mac, apNodes);

    // UE : 10.0.1.1 ; AP : 10.0.1.2
    Ipv4AddressHelper wifiAddress;

    wifiAddress.SetBase(
        "10.0.1.0",
        "255.255.255.0");

    NetDeviceContainer wifiDevices;

    wifiDevices.Add(ueWifiDevices);
    wifiDevices.Add(apWifiDevices);

    Ipv4InterfaceContainer wifiInterfaces =
        wifiAddress.Assign(wifiDevices);

    Ipv4Address ueWifiAddress =
        wifiInterfaces.GetAddress(0);

    Ipv4Address apWifiAddress =
        wifiInterfaces.GetAddress(1);

    // --------------------------------------------------------
    // H. LIEN AP - REMOTE HOST
    // --------------------------------------------------------

    PointToPointHelper wifiP2p;

    wifiP2p.SetDeviceAttribute(
        "DataRate",
        StringValue("100Gbps"));

    wifiP2p.SetDeviceAttribute(
        "Mtu",
        UintegerValue(1500));

    wifiP2p.SetChannelAttribute(
        "Delay",
        StringValue("10ms"));

    NetDeviceContainer wifiInternetDevices =
        wifiP2p.Install(ap, remoteHost);

    Ipv4AddressHelper wifiInternetAddress;

    wifiInternetAddress.SetBase(
        "2.0.0.0",
        "255.0.0.0");

    Ipv4InterfaceContainer wifiInternetInterfaces =
        wifiInternetAddress.Assign(wifiInternetDevices);

    Ipv4Address apInternetAddress =
        wifiInternetInterfaces.GetAddress(0);

    Ipv4Address remoteWifiAddress =
        wifiInternetInterfaces.GetAddress(1);

    // --------------------------------------------------------
    // I. ROUTAGE
    // --------------------------------------------------------

    Ptr<Ipv4> apIpv4 = ap->GetObject<Ipv4>();

    uint32_t apWifiInterface =
        apIpv4->GetInterfaceForDevice(
            apWifiDevices.Get(0));

    uint32_t apP2pInterface =
        apIpv4->GetInterfaceForDevice(
            wifiInternetDevices.Get(0));

    apIpv4->SetForwarding(apWifiInterface, true);
    apIpv4->SetForwarding(apP2pInterface, true);

    uint32_t ueWifiInterface =
        ue->GetObject<Ipv4>()->GetInterfaceForDevice(
            ueWifiDevices.Get(0));

    ueRouting->AddHostRouteTo(
        remoteWifiAddress,
        apWifiAddress,
        ueWifiInterface);

    Ptr<Ipv4> remoteIpv4 =
        remoteHost->GetObject<Ipv4>();

    Ptr<Ipv4StaticRouting> remoteRouting =
        routingHelper.GetStaticRouting(remoteIpv4);

    uint32_t remoteWifiInterface =
        remoteIpv4->GetInterfaceForDevice(
            wifiInternetDevices.Get(1));

    remoteRouting->AddNetworkRouteTo(
        Ipv4Address("10.0.1.0"),
        Ipv4Mask("255.255.255.0"),
        apInternetAddress,
        remoteWifiInterface);

    uint32_t remoteLteInterface =
        remoteIpv4->GetInterfaceForDevice(
            lteInternetDevices.Get(1));

    remoteRouting->AddNetworkRouteTo(
        Ipv4Address("7.0.0.0"),
        Ipv4Mask("255.0.0.0"),
        lteInternetInterfaces.GetAddress(0),
        remoteLteInterface);

    // --------------------------------------------------------
    // J. SERVEURS UDP
    // --------------------------------------------------------

    const uint16_t udpPort = 9000;

    PacketSinkHelper lteUdpHelper(
        "ns3::UdpSocketFactory",
        InetSocketAddress(remoteLteAddress, udpPort));

    ApplicationContainer lteUdpApps =
        lteUdpHelper.Install(remoteHost);

    lteUdpApps.Start(Seconds(0.5));
    lteUdpApps.Stop(Seconds(44.5));

    PacketSinkHelper wifiUdpHelper(
        "ns3::UdpSocketFactory",
        InetSocketAddress(remoteWifiAddress, udpPort));

    ApplicationContainer wifiUdpApps =
        wifiUdpHelper.Install(remoteHost);

    wifiUdpApps.Start(Seconds(0.5));
    wifiUdpApps.Stop(Seconds(44.5));

    // --------------------------------------------------------
    // K. SERVEUR TCP LTE
    // --------------------------------------------------------

    const uint16_t tcpPort = 9002;

    PacketSinkHelper tcpSinkHelper(
        "ns3::TcpSocketFactory",
        InetSocketAddress(Ipv4Address::GetAny(), tcpPort));

    ApplicationContainer tcpSinkApps =
        tcpSinkHelper.Install(remoteHost);

    tcpSinkApps.Start(Seconds(0.5));
    tcpSinkApps.Stop(Seconds(44.5));

    // --------------------------------------------------------
    // L. CLIENT UDP
    // --------------------------------------------------------

    Ptr<DynamicUdpClient> udpClient =
        CreateObject<DynamicUdpClient>();

    udpClient->Setup(
        remoteLteAddress,
        remoteWifiAddress,
        udpPort,
        &wifiSelected,
        packetSize,
        MicroSeconds(packetIntervalUs));

    ue->AddApplication(udpClient);

    udpClient->SetStartTime(Seconds(applicationStart));
    udpClient->SetStopTime(Seconds(applicationStop));

    // --------------------------------------------------------
    // M. CLIENT TCP : TOUJOURS LTE
    // --------------------------------------------------------

    OnOffHelper tcpClient(
        "ns3::TcpSocketFactory",
        InetSocketAddress(remoteLteAddress, tcpPort));

    tcpClient.SetAttribute(
        "DataRate",
        StringValue("1Mbps"));

    tcpClient.SetAttribute(
        "PacketSize",
        UintegerValue(1024));

    tcpClient.SetAttribute(
        "OnTime",
        StringValue(
            "ns3::ConstantRandomVariable[Constant=1]"));

    tcpClient.SetAttribute(
        "OffTime",
        StringValue(
            "ns3::ConstantRandomVariable[Constant=0]"));

    ApplicationContainer tcpClientApps =
        tcpClient.Install(ue);

    tcpClientApps.Start(Seconds(applicationStart));
    tcpClientApps.Stop(Seconds(applicationStop));

    // --------------------------------------------------------
    // N. MESURES UDP PAR PACKETSINK
    // --------------------------------------------------------

    std::vector<RxEvent> udpRxEvents;

    uint64_t lteUdpPackets = 0;
    uint64_t wifiUdpPackets = 0;

    Ptr<PacketSink> lteUdpSink =
        DynamicCast<PacketSink>(lteUdpApps.Get(0));

    Ptr<PacketSink> wifiUdpSink =
        DynamicCast<PacketSink>(wifiUdpApps.Get(0));

    lteUdpSink->TraceConnectWithoutContext(
        "Rx",
        MakeBoundCallback(
            &RecordUdpReception,
            &udpRxEvents,
            &lteUdpPackets));

    wifiUdpSink->TraceConnectWithoutContext(
        "Rx",
        MakeBoundCallback(
            &RecordUdpReception,
            &udpRxEvents,
            &wifiUdpPackets));

    // --------------------------------------------------------
    // O. DEMARRAGE DE LA POLITIQUE
    // --------------------------------------------------------

    if (policy == B8)
    {
        std::cout
            << "\nPolitique reseau B8 :"
            << "\nUDP (2 Mbps > 1 Mbps) -> Wi-Fi"
            << "\nTCP -> LTE"
            << "\nDecision fixe au debut du flux."
            << std::endl;
    }
    else
    {
        double entry =
            (policy == B3) ? b3Threshold : b5Entry;

        double exit =
            (policy == B3) ? b3Threshold : b5Exit;

        std::cout
            << "\nSurveillance de la distance active."
            << "\nSeuil entree : " << entry << " m"
            << "\nSeuil sortie : " << exit << " m"
            << "\nPeriode de verification : 500 ms"
            << std::endl;

        Simulator::Schedule(
            Seconds(1.01),
            &CheckPolicy,
            ue,
            ap,
            policy,
            &wifiSelected,
            &switchCount,
            entry,
            exit);
    }

    // --------------------------------------------------------
    // P. INSTALLATION FLOWMONITOR
    // --------------------------------------------------------

    FlowMonitorHelper flowmonHelper;

    Ptr<FlowMonitor> flowMonitor =
        flowmonHelper.InstallAll();

    // --------------------------------------------------------
    // Q. EXECUTION
    // --------------------------------------------------------

    Simulator::Stop(Seconds(simulationTime));

    Simulator::Run();

    // Mise a jour des statistiques de pertes FlowMonitor
    flowMonitor->CheckForLostPackets();

    // --------------------------------------------------------
    // R. STATISTIQUES FLOWMONITOR POUR LE FLUX UDP
    // --------------------------------------------------------

    Ptr<Ipv4FlowClassifier> classifier =
        DynamicCast<Ipv4FlowClassifier>(
            flowmonHelper.GetClassifier());

    std::map<FlowId, FlowMonitor::FlowStats> flowStats =
        flowMonitor->GetFlowStats();

    uint64_t fmUdpTxPackets = 0;
    uint64_t fmUdpRxPackets = 0;
    uint64_t fmUdpLostPackets = 0;
    uint64_t fmUdpRxBytes = 0;

    double fmUdpDelaySum = 0.0;
    uint32_t fmUdpFlowCount = 0;

    for (const auto& flow : flowStats)
    {
        Ipv4FlowClassifier::FiveTuple tuple =
            classifier->FindFlow(flow.first);

        // UDP = protocole IP 17 ; port destination = 9000
        if (tuple.protocol == 17 &&
            tuple.destinationPort == udpPort)
        {
            fmUdpFlowCount++;

            fmUdpTxPackets += flow.second.txPackets;
            fmUdpRxPackets += flow.second.rxPackets;
            fmUdpLostPackets += flow.second.lostPackets;
            fmUdpRxBytes += flow.second.rxBytes;

            fmUdpDelaySum +=
                flow.second.delaySum.GetSeconds();
        }
    }

    double fmUdpMeanDelayMs = 0.0;

    if (fmUdpRxPackets > 0)
    {
        fmUdpMeanDelayMs =
            1000.0 * fmUdpDelaySum / fmUdpRxPackets;
    }

    // --------------------------------------------------------
    // S. RESULTATS PACKETSINK
    // --------------------------------------------------------

    uint64_t lteUdpBytes =
        lteUdpSink->GetTotalRx();

    uint64_t wifiUdpBytes =
        wifiUdpSink->GetTotalRx();

    Ptr<PacketSink> tcpSink =
        DynamicCast<PacketSink>(tcpSinkApps.Get(0));

    uint64_t tcpBytes =
        tcpSink->GetTotalRx();

    uint64_t totalBytes =
        lteUdpBytes + wifiUdpBytes + tcpBytes;

    // Part du trafic total recu sur Wi-Fi
    double offloadingRate = 0.0;

    if (totalBytes > 0)
    {
        offloadingRate =
            100.0 * static_cast<double>(wifiUdpBytes)
            / static_cast<double>(totalBytes);
    }

    InterruptionResults interruptions =
        MeasureInterruptions(
            udpRxEvents,
            applicationStart,
            applicationStop,
            udpRateMbps);

    uint64_t txPackets =
        udpClient->GetTxPackets();

    uint64_t receivedPackets =
        lteUdpPackets + wifiUdpPackets;

    uint64_t lostPackets =
        (txPackets > receivedPackets)
            ? txPackets - receivedPackets
            : 0;

    // --------------------------------------------------------
    // T. AFFICHAGE DES RESULTATS
    // --------------------------------------------------------

    std::cout << std::fixed << std::setprecision(3);

    std::cout
        << "\n\n============================================"
        << "\n RESULTATS B9 - " << policyName
        << "\n============================================"
        << "\nUDP recu via LTE       : "
        << lteUdpBytes << " octets"

        << "\nUDP recu via Wi-Fi     : "
        << wifiUdpBytes << " octets"

        << "\nTCP recu via LTE       : "
        << tcpBytes << " octets"

        << "\nTotal recu             : "
        << totalBytes << " octets"

        << "\n--------------------------------------------"
        << "\nNombre de bascules     : "
        << switchCount

        << "\nPart du trafic total recu sur Wi-Fi : "
        << offloadingRate << " %"

        << "\n--------------------------------------------"
        << "\nMESURES PACKETSINK - APPLICATION"

        << "\nPaquets UDP emis       : "
        << txPackets

        << "\nPaquets UDP recus      : "
        << receivedPackets

        << "\nPaquets UDP non recus  : "
        << lostPackets

        << "\n--------------------------------------------"
        << "\nINTERRUPTIONS - FENETRE GLISSANTE"

        << "\nDebit UDP nominal      : "
        << udpRateMbps << " Mbps"

        << "\nSeuil interruption     : "
        << udpRateMbps * 0.5 << " Mbps"

        << "\nFenetre d'observation  : 100 ms"
        << "\nPas de mesure          : 10 ms"

        << "\nNombre d'episodes      : "
        << interruptions.episodes

        << "\nDuree cumulee sous seuil : "
        << interruptions.totalDuration << " s"

        << "\nEpisode maximal        : "
        << interruptions.maxDuration << " s"

        << "\n--------------------------------------------"
        << "\nFLOWMONITOR - STATISTIQUES AU NIVEAU IP"

        << "\nNombre de flux UDP identifies : "
        << fmUdpFlowCount

        << "\nPaquets UDP emis (IP)          : "
        << fmUdpTxPackets

        << "\nPaquets UDP recus (IP)         : "
        << fmUdpRxPackets

        << "\nPaquets UDP perdus (IP)        : "
        << fmUdpLostPackets

        << "\nOctets UDP recus (IP)          : "
        << fmUdpRxBytes

        << "\nDelai moyen UDP                : "
        << fmUdpMeanDelayMs << " ms"

        << "\n============================================"
        << std::endl;

    if (policy == B8)
    {
        std::cout
            << "\nRemarque : B8 applique une decision fixe par flux."
            << "\nAucun basculement en cours de flux n'est prevu."
            << std::endl;
    }

    Simulator::Destroy();

    return 0;
}
