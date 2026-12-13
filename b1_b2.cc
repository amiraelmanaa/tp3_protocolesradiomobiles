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

using namespace ns3;

NS_LOG_COMPONENT_DEFINE("Tp3EmnaB1B2");

// Fichier CSV pour enregistrer chaque paquet reçu (servira pour la fenêtre de 100 ms en B4)
std::ofstream rxTraceFile;

// Callback déclenché à chaque paquet reçu par le serveur (PacketSink)
void RxPacketCallback(Ptr<const Packet> packet, const Address &from) {
    rxTraceFile << Simulator::Now().GetSeconds() << "," << packet->GetSize() << "\n";
}

int main(int argc, char *argv[]) {
    // 1. Paramètres figés de l'équipe (Section 3)
    RngSeedManager::SetSeed(1);
    RngSeedManager::SetRun(1);

    double simTime = 45.0; // Durée de simulation : 45 s

    // 2. Création des Helpers LTE et EPC (Cœur de réseau 4G)
    Ptr<LteHelper> lteHelper = CreateObject<LteHelper>();
    Ptr<PointToPointEpcHelper> epcHelper = CreateObject<PointToPointEpcHelper>();
    lteHelper->SetEpcHelper(epcHelper);
    Ptr<Node> pgw = epcHelper->GetPgwNode();

    // 3. Création du serveur distant (Remote Host) et raccordement au PGW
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

    // 4. Création des nœuds : 1 eNodeB, 1 AP Wi-Fi, 1 UE
    NodeContainer enbNodes;
    enbNodes.Create(1);
    NodeContainer apNodes;
    apNodes.Create(1);
    NodeContainer ueNodes;
    ueNodes.Create(1);

    // 5. Raccordement de l'AP Wi-Fi au Remote Host (indispensable pour le routage Wi-Fi !)
    internet.Install(apNodes);
    NetDeviceContainer apRemoteDevices = p2ph.Install(apNodes.Get(0), remoteHost);
    ipv4h.SetBase("2.0.0.0", "255.0.0.0");
    Ipv4InterfaceContainer apRemoteIpIface = ipv4h.Assign(apRemoteDevices);

    // 6. Configuration de la mobilité (Positions exactes de la Section 3)
    MobilityHelper mobility;
    Ptr<ListPositionAllocator> posAlloc = CreateObject<ListPositionAllocator>();
    posAlloc->Add(Vector(0.0, 0.0, 30.0));    // eNodeB en (0, 0, 30)
    posAlloc->Add(Vector(150.0, 0.0, 3.0));   // AP Wi-Fi en (150, 0, 3)
    mobility.SetPositionAllocator(posAlloc);
    mobility.SetMobilityModel("ns3::ConstantPositionMobilityModel");
    mobility.Install(enbNodes);
    mobility.Install(apNodes);

    // UE mobile : départ (50, 10, 1.5), vitesse (5, 0, 0) m/s
    mobility.SetMobilityModel("ns3::ConstantVelocityMobilityModel");
    mobility.Install(ueNodes);
    Ptr<ConstantVelocityMobilityModel> ueMob = ueNodes.Get(0)->GetObject<ConstantVelocityMobilityModel>();
    ueMob->SetPosition(Vector(50.0, 10.0, 1.5));
    ueMob->SetVelocity(Vector(5.0, 0.0, 0.0));

    // 7. Installation de la pile IP sur l'UE et des interfaces LTE + Wi-Fi
    internet.Install(ueNodes);

    // Interface LTE
    NetDeviceContainer enbLteDevs = lteHelper->InstallEnbDevice(enbNodes);
    NetDeviceContainer ueLteDevs = lteHelper->InstallUeDevice(ueNodes);
    Ipv4InterfaceContainer ueLteIpIface = epcHelper->AssignUeIpv4Address(ueLteDevs);
    lteHelper->Attach(ueLteDevs);

    // Interface Wi-Fi 802.11n
    YansWifiChannelHelper wifiChannel = YansWifiChannelHelper::Default();
    YansWifiPhyHelper wifiPhy;
    wifiPhy.SetChannel(wifiChannel.Create());

    WifiHelper wifi;
    wifi.SetStandard(WIFI_STANDARD_802_11n);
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

    // 8. Configuration du routage IP (B1/B2 : trafic par défaut sur LTE)
    Ipv4StaticRoutingHelper routingHelper;
    
    // Route sur l'UE : par défaut vers la passerelle LTE
    Ptr<Ipv4StaticRouting> ueRouting = routingHelper.GetStaticRouting(ueNodes.Get(0)->GetObject<Ipv4>());
    ueRouting->SetDefaultRoute(epcHelper->GetUeDefaultGatewayAddress(), 1); // Interface 1 = LTE

    // Route sur l'AP Wi-Fi pour relayer le trafic Wi-Fi vers le Remote Host
    Ptr<Ipv4StaticRouting> apRouting = routingHelper.GetStaticRouting(apNodes.Get(0)->GetObject<Ipv4>());
    apRouting->AddNetworkRouteTo(Ipv4Address("2.0.0.0"), Ipv4Mask("255.0.0.0"), 1);
    apRouting->AddNetworkRouteTo(Ipv4Address("1.0.0.0"), Ipv4Mask("255.0.0.0"),
                                 apRemoteIpIface.GetAddress(1), 1);

    // Routes sur le Remote Host pour savoir répondre vers LTE (7.0.0.0) et Wi-Fi (10.0.1.0)
    Ptr<Ipv4StaticRouting> remoteRouting = routingHelper.GetStaticRouting(remoteHost->GetObject<Ipv4>());
    remoteRouting->AddNetworkRouteTo(Ipv4Address("7.0.0.0"), Ipv4Mask("255.0.0.0"), 1);
    remoteRouting->AddNetworkRouteTo(Ipv4Address("10.0.1.0"), Ipv4Mask("255.255.255.0"), 2);

    // 9. Trafic applicatif (B2) : UDP CBR 2 Mbps, paquets de 1024 octets (UE -> Remote Host)
    uint16_t port = 5000;
    PacketSinkHelper sinkHelper("ns3::UdpSocketFactory", InetSocketAddress(Ipv4Address::GetAny(), port));
    ApplicationContainer sinkApp = sinkHelper.Install(remoteHost);
    sinkApp.Start(Seconds(0.5));
    sinkApp.Stop(Seconds(simTime));

    // Connexion de notre trace Rx sur le PacketSink
    rxTraceFile.open("rx_packets_b1_b2.csv");
    rxTraceFile << "Time,Bytes\n";
    sinkApp.Get(0)->TraceConnectWithoutContext("Rx", MakeCallback(&RxPacketCallback));

    OnOffHelper onoff("ns3::UdpSocketFactory", InetSocketAddress(remoteHostAddr, port));
    onoff.SetConstantRate(DataRate("2Mbps"), 1024);
    ApplicationContainer clientApp = onoff.Install(ueNodes.Get(0));
    clientApp.Start(Seconds(1.0));
    clientApp.Stop(Seconds(simTime));

    // 10. Instrumentation : Traces Pcap + FlowMonitor
    p2ph.EnablePcap("trace_b1_b2_p2p", remoteHost->GetId(), 1); // Capture sur le lien PGW <-> RemoteHost
    wifiPhy.EnablePcap("trace_b1_b2_wifi", ueWifiDev.Get(0));   // Capture sur l'interface Wi-Fi de l'UE

    FlowMonitorHelper flowmon;
    Ptr<FlowMonitor> monitor = flowmon.InstallAll();

    // Lancement de la simulation
    Simulator::Stop(Seconds(simTime));
    Simulator::Run();

    // 11. Affichage des résultats FlowMonitor
    monitor->CheckForLostPackets();
    Ptr<Ipv4FlowClassifier> classifier = DynamicCast<Ipv4FlowClassifier>(flowmon.GetClassifier());
    FlowMonitor::FlowStatsContainer stats = monitor->GetFlowStats();

    for (auto const &flow : stats) {
        Ipv4FlowClassifier::FiveTuple t = classifier->FindFlow(flow.first);
        std::cout << "Flux " << flow.first << " (" << t.sourceAddress << " -> " << t.destinationAddress << ")\n";
        std::cout << "  Paquets émis : " << flow.second.txPackets << " | Reçus : " << flow.second.rxPackets
                  << " | Perdus : " << flow.second.lostPackets << "\n";
        double duration = flow.second.timeLastRxPacket.GetSeconds() - flow.second.timeFirstTxPacket.GetSeconds();
        double throughputMbps = (flow.second.rxBytes * 8.0) / (duration * 1e6);
        double meanDelayMs = (flow.second.delaySum.GetSeconds() / flow.second.rxPackets) * 1000.0;
        std::cout << "  Débit moyen : " << throughputMbps << " Mbps | Délai moyen : " << meanDelayMs << " ms\n";
    }

    rxTraceFile.close();
    Simulator::Destroy();
    return 0;
}
