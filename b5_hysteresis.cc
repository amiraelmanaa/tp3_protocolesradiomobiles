#include "ns3/core-module.h"
#include "ns3/network-module.h"
#include "ns3/internet-module.h"
#include "ns3/mobility-module.h"
#include "ns3/lte-module.h"
#include "ns3/wifi-module.h"
#include "ns3/point-to-point-module.h"
#include "ns3/applications-module.h"
#include "ns3/flow-monitor-module.h"
#include <fstream>
#include <iomanip>
#include <algorithm>
#include <string>

using namespace ns3;

NS_LOG_COMPONENT_DEFINE("Tp3EmnaB5Hysteresis");

std::ofstream txSeqFile;
std::ofstream rxSeqFile;
std::ofstream handoverLogFile;

// État courant pour la décision de bascule (false = LTE, true = Wi-Fi)
bool isUsingWifi = false;
uint32_t switchCount = 0;

// Dernier chemin physique réellement emprunté à l'arrivée sur le Remote Host
bool g_lastRxViaWifi = false;

void RxViaWifiPath(Ptr<const Packet> p) { g_lastRxViaWifi = true; }
void RxViaLtePath(Ptr<const Packet> p)  { g_lastRxViaWifi = false; }

// Appelé à chaque paquet émis par l'UE (numéro de séquence + estampille)
void TxSeqCallback(Ptr<const Packet> p, const Address &from, const Address &to,
                   const SeqTsSizeHeader &h) {
    txSeqFile << h.GetSeq() << "," << Simulator::Now().GetSeconds() << "\n";
}

// Appelé à chaque paquet reçu par le serveur distant
void RxSeqCallback(Ptr<const Packet> p, const Address &from, const Address &to,
                   const SeqTsSizeHeader &h) {
    rxSeqFile << h.GetSeq() << ","
              << h.GetTs().GetSeconds() << ","
              << Simulator::Now().GetSeconds() << ","
              << (g_lastRxViaWifi ? 1 : 0) << "\n";
}

// Trace d'association Wi-Fi de l'UE à l'AP
void AssocCallback(Mac48Address bssid) {
    std::cout << "[t = " << Simulator::Now().GetSeconds()
              << " s] UE associé à l'AP Wi-Fi (BSSID = " << bssid << ")\n";
}

// Remplace TOUTES les routes par défaut au lieu d'en empiler une nouvelle
void SwitchDefaultRoute(Ptr<Ipv4StaticRouting> r, Ipv4Address gw, uint32_t ifIdx) {
    for (uint32_t i = 0; i < r->GetNRoutes(); ) {
        if (r->GetRoute(i).IsDefault()) {
            r->RemoveRoute(i);
        } else {
            ++i;
        }
    }
    r->SetDefaultRoute(gw, ifIdx);
}

// Décision périodique avec hystérésis :
//  - on entre dans le Wi-Fi seulement depuis le LTE et si distance < enterThr
//  - on sort du Wi-Fi seulement depuis le Wi-Fi et si distance > exitThr
//  - entre les deux seuils (zone morte), on ne change rien
// Avec enterThr == exitThr, on retrouve le seuil unique de B3.
void CheckOffloadCondition(Ptr<Node> ue, Ptr<Node> ap,
                           Ptr<Ipv4StaticRouting> ueRouting,
                           Ipv4Address wifiGw, uint32_t wifiIfIndex,
                           Ipv4Address lteGw, uint32_t lteIfIndex,
                           double enterThr, double exitThr) {
    double distance = ue->GetObject<MobilityModel>()->GetDistanceFrom(ap->GetObject<MobilityModel>());
    double now = Simulator::Now().GetSeconds();

    if (!isUsingWifi && distance < enterThr) {
        isUsingWifi = true;
        switchCount++;
        std::cout << "[t = " << now << " s] Bascule LTE -> WiFi (distance = " << distance << " m)\n";
        handoverLogFile << now << ",LTE_TO_WIFI," << distance << "\n";
        SwitchDefaultRoute(ueRouting, wifiGw, wifiIfIndex);
    } else if (isUsingWifi && distance > exitThr) {
        isUsingWifi = false;
        switchCount++;
        std::cout << "[t = " << now << " s] Bascule WiFi -> LTE (distance = " << distance << " m)\n";
        handoverLogFile << now << ",WIFI_TO_LTE," << distance << "\n";
        SwitchDefaultRoute(ueRouting, lteGw, lteIfIndex);
    }

    Simulator::Schedule(Seconds(0.5), &CheckOffloadCondition,
                        ue, ap, ueRouting, wifiGw, wifiIfIndex, lteGw, lteIfIndex,
                        enterThr, exitThr);
}

int main(int argc, char *argv[]) {
    // Paramètres de ligne de commande
    double enterThr = 40.0;           // seuil d'entrée dans le Wi-Fi (m)
    double exitThr  = 60.0;           // seuil de sortie du Wi-Fi (m)
    std::string tag = "b5_hyst";      // suffixe des fichiers de sortie

    CommandLine cmd(_FILE_);
    cmd.AddValue("enter", "Seuil d'entrée en WiFi (m)", enterThr);
    cmd.AddValue("exit",  "Seuil de sortie du WiFi (m)", exitThr);
    cmd.AddValue("tag",   "Étiquette des fichiers de sortie", tag);
    cmd.Parse(argc, argv);

    if (enterThr > exitThr) {
        std::cout << "Attention : enter (" << enterThr << ") > exit (" << exitThr
                  << ") : configuration incohérente.\n";
    }

    // Valeurs figées de l'équipe
    RngSeedManager::SetSeed(1);
    RngSeedManager::SetRun(1);

    double simTime = 45.0;

    std::cout << "Seuils : entrée " << enterThr << " m | sortie " << exitThr
              << " m | étiquette = " << tag << "\n";

    // 1. LTE & EPC
    Ptr<LteHelper> lteHelper = CreateObject<LteHelper>();
    Ptr<PointToPointEpcHelper> epcHelper = CreateObject<PointToPointEpcHelper>();
    lteHelper->SetEpcHelper(epcHelper);
    Ptr<Node> pgw = epcHelper->GetPgwNode();

    // 2. Remote Host
    NodeContainer remoteHostContainer;
    remoteHostContainer.Create(1);
    Ptr<Node> remoteHost = remoteHostContainer.Get(0);
    InternetStackHelper internet;
    internet.Install(remoteHostContainer);

    PointToPointHelper p2ph;
    p2ph.SetDeviceAttribute("DataRate", DataRateValue(DataRate("100Gb/s")));
    p2ph.SetDeviceAttribute("Mtu", UintegerValue(1500));
    p2ph.SetChannelAttribute("Delay", TimeValue(MilliSeconds(10)));
    NetDeviceContainer pgwRemoteDevices = p2ph.Install(pgw, remoteHost);

    Ipv4AddressHelper ipv4h;
    ipv4h.SetBase("1.0.0.0", "255.0.0.0");
    Ipv4InterfaceContainer pgwRemoteIpIface = ipv4h.Assign(pgwRemoteDevices);
    Ipv4Address remoteHostAddr = pgwRemoteIpIface.GetAddress(1);

    // 3. Nœuds : eNodeB, AP Wi-Fi, UE
    NodeContainer enbNodes;
    enbNodes.Create(1);
    NodeContainer apNodes;
    apNodes.Create(1);
    NodeContainer ueNodes;
    ueNodes.Create(1);

    // Liaison AP Wi-Fi <-> Remote Host
    internet.Install(apNodes);
    NetDeviceContainer apRemoteDevices = p2ph.Install(apNodes.Get(0), remoteHost);
    ipv4h.SetBase("2.0.0.0", "255.0.0.0");
    Ipv4InterfaceContainer apRemoteIpIface = ipv4h.Assign(apRemoteDevices);

    // 4. Mobilité
    MobilityHelper mobility;
    Ptr<ListPositionAllocator> posAlloc = CreateObject<ListPositionAllocator>();
    posAlloc->Add(Vector(0.0, 0.0, 30.0));    // eNodeB
    posAlloc->Add(Vector(150.0, 0.0, 3.0));   // AP Wi-Fi
    mobility.SetPositionAllocator(posAlloc);
    mobility.SetMobilityModel("ns3::ConstantPositionMobilityModel");
    mobility.Install(enbNodes);
    mobility.Install(apNodes);

    mobility.SetMobilityModel("ns3::ConstantVelocityMobilityModel");
    mobility.Install(ueNodes);
    Ptr<ConstantVelocityMobilityModel> ueMob = ueNodes.Get(0)->GetObject<ConstantVelocityMobilityModel>();
    ueMob->SetPosition(Vector(50.0, 10.0, 1.5));
    ueMob->SetVelocity(Vector(5.0, 0.0, 0.0));

    // 5. Interfaces LTE et Wi-Fi sur l'UE
    internet.Install(ueNodes);

    NetDeviceContainer enbLteDevs = lteHelper->InstallEnbDevice(enbNodes);
    NetDeviceContainer ueLteDevs = lteHelper->InstallUeDevice(ueNodes);
    Ipv4InterfaceContainer ueLteIpIface = epcHelper->AssignUeIpv4Address(ueLteDevs);
    lteHelper->Attach(ueLteDevs);
    lteHelper->EnableTraces();

    YansWifiChannelHelper wifiChannel = YansWifiChannelHelper::Default();
    YansWifiPhyHelper wifiPhy;
    wifiPhy.SetChannel(wifiChannel.Create());

    WifiHelper wifi;
    wifi.SetStandard(WIFI_STANDARD_80211n);
    WifiMacHelper wifiMac;
    Ssid ssid = Ssid("offload-ap");

    wifiMac.SetType("ns3::StaWifiMac", "Ssid", SsidValue(ssid), "ActiveProbing", BooleanValue(false));
    NetDeviceContainer ueWifiDev = wifi.Install(wifiPhy, wifiMac, ueNodes);

    wifiMac.SetType("ns3::ApWifiMac", "Ssid", SsidValue(ssid));
    NetDeviceContainer apWifiDev = wifi.Install(wifiPhy, wifiMac, apNodes);

    Ipv4AddressHelper ipv4Wifi;
    ipv4Wifi.SetBase("10.0.1.0", "255.255.255.0");
    Ipv4InterfaceContainer ueWifiIpIface = ipv4Wifi.Assign(ueWifiDev);
    Ipv4InterfaceContainer apWifiIpIface = ipv4Wifi.Assign(apWifiDev);

    // 6. Routage IP
    Ipv4StaticRoutingHelper routingHelper;
    Ptr<Ipv4> ueIpv4 = ueNodes.Get(0)->GetObject<Ipv4>();
    Ptr<Ipv4StaticRouting> ueRouting = routingHelper.GetStaticRouting(ueIpv4);

    uint32_t lteIfIndex = ueIpv4->GetInterfaceForDevice(ueLteDevs.Get(0));
    uint32_t wifiIfIndex = ueIpv4->GetInterfaceForDevice(ueWifiDev.Get(0));
    Ipv4Address lteGw = epcHelper->GetUeDefaultGatewayAddress();
    Ipv4Address wifiGw = apWifiIpIface.GetAddress(0); // Passerelle = AP Wi-Fi

    SwitchDefaultRoute(ueRouting, lteGw, lteIfIndex); // départ sur LTE

    // Route sur l'AP vers 1.0.0.0/8 (Remote Host)
    Ptr<Ipv4> apIpv4 = apNodes.Get(0)->GetObject<Ipv4>();
    Ptr<Ipv4StaticRouting> apRouting = routingHelper.GetStaticRouting(apIpv4);
    uint32_t apP2pIfIndex = apIpv4->GetInterfaceForDevice(apRemoteDevices.Get(0));
    apRouting->AddNetworkRouteTo(Ipv4Address("1.0.0.0"), Ipv4Mask("255.0.0.0"),
                                 apRemoteIpIface.GetAddress(1), apP2pIfIndex);

    Ptr<Ipv4StaticRouting> remoteRouting = routingHelper.GetStaticRouting(remoteHost->GetObject<Ipv4>());
    remoteRouting->AddNetworkRouteTo(Ipv4Address("7.0.0.0"), Ipv4Mask("255.0.0.0"), 1);
    remoteRouting->AddNetworkRouteTo(Ipv4Address("10.0.1.0"), Ipv4Mask("255.255.255.0"), 2);

    // 7. Trafic applicatif UDP CBR 2 Mbps (1024 octets) avec en-tête SeqTsSizeHeader
    uint16_t port = 5000;
    PacketSinkHelper sinkHelper("ns3::UdpSocketFactory", InetSocketAddress(Ipv4Address::GetAny(), port));
    sinkHelper.SetAttribute("EnableSeqTsSizeHeader", BooleanValue(true));
    ApplicationContainer sinkApp = sinkHelper.Install(remoteHost);
    sinkApp.Start(Seconds(0.5));
    sinkApp.Stop(Seconds(simTime));

    // Chemin physique réel : MacRx côté Remote Host
    apRemoteDevices.Get(1)->TraceConnectWithoutContext("MacRx", MakeCallback(&RxViaWifiPath));
    pgwRemoteDevices.Get(1)->TraceConnectWithoutContext("MacRx", MakeCallback(&RxViaLtePath));

    OnOffHelper onoff("ns3::UdpSocketFactory", InetSocketAddress(remoteHostAddr, port));
    onoff.SetConstantRate(DataRate("2Mbps"), 1024);
    onoff.SetAttribute("EnableSeqTsSizeHeader", BooleanValue(true));
    ApplicationContainer clientApp = onoff.Install(ueNodes.Get(0));
    clientApp.Start(Seconds(1.0));
    clientApp.Stop(Seconds(simTime));

    // Fichiers CSV (précision 1 µs), nommés selon l'étiquette
    txSeqFile.open("tx_seq_" + tag + ".csv");
    txSeqFile << std::fixed << std::setprecision(6);
    txSeqFile << "Seq,TxTime\n";

    rxSeqFile.open("rx_seq_" + tag + ".csv");
    rxSeqFile << std::fixed << std::setprecision(6);
    rxSeqFile << "Seq,TxTime,RxTime,Interface\n";

    handoverLogFile.open("switches_" + tag + ".csv");
    handoverLogFile << std::fixed << std::setprecision(6);
    handoverLogFile << "Time,Event,Distance\n";

    clientApp.Get(0)->TraceConnectWithoutContext("TxWithSeqTsSize", MakeCallback(&TxSeqCallback));
    sinkApp.Get(0)->TraceConnectWithoutContext("RxWithSeqTsSize", MakeCallback(&RxSeqCallback));

    // 8. Décision de bascule toutes les 0,5 s
    Simulator::Schedule(Seconds(0.5), &CheckOffloadCondition,
                        ueNodes.Get(0), apNodes.Get(0),
                        ueRouting, wifiGw, wifiIfIndex, lteGw, lteIfIndex,
                        enterThr, exitThr);

    // Trace d'association Wi-Fi
    Config::ConnectWithoutContext(
        "/NodeList/*/DeviceList/*/$ns3::WifiNetDevice/Mac/$ns3::StaWifiMac/Assoc",
        MakeCallback(&AssocCallback));

    // 9. FlowMonitor
    FlowMonitorHelper flowmon;
    Ptr<FlowMonitor> monitor = flowmon.InstallAll();

    Simulator::Stop(Seconds(simTime));
    Simulator::Run();

    std::cout << "\nNombre total de bascules : " << switchCount << "\n";

    monitor->CheckForLostPackets();
    Ptr<Ipv4FlowClassifier> classifier = DynamicCast<Ipv4FlowClassifier>(flowmon.GetClassifier());
    FlowMonitor::FlowStatsContainer stats = monitor->GetFlowStats();

    uint64_t totTx = 0, totRx = 0, totRxBytes = 0;
    double totDelay = 0.0, firstTx = 1e9, lastRx = 0.0;

    for (auto const &flow : stats) {
        Ipv4FlowClassifier::FiveTuple t = classifier->FindFlow(flow.first);
        if (t.destinationPort != port) continue;
        std::cout << "  Sous-flux " << t.sourceAddress << " -> " << t.destinationAddress
                  << " : tx=" << flow.second.txPackets << " rx=" << flow.second.rxPackets << "\n";
        totTx += flow.second.txPackets;
        totRx += flow.second.rxPackets;
        totRxBytes += flow.second.rxBytes;
        totDelay += flow.second.delaySum.GetSeconds();
        firstTx = std::min(firstTx, flow.second.timeFirstTxPacket.GetSeconds());
        lastRx  = std::max(lastRx,  flow.second.timeLastRxPacket.GetSeconds());
    }

    if (totRx > 0 && lastRx > firstTx) {
        std::cout << "TOTAL : émis " << totTx << " | reçus " << totRx
                  << " | perdus " << (totTx - totRx) << "\n";
        std::cout << "Débit moyen : " << (totRxBytes * 8.0) / ((lastRx - firstTx) * 1e6) << " Mbps"
                  << " | Délai moyen : " << (totDelay / totRx) * 1000.0 << " ms\n";
    }

    txSeqFile.close();
    rxSeqFile.close();
    handoverLogFile.close();
    Simulator::Destroy();
    return 0;
}
