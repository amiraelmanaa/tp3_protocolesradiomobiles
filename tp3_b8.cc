
#include "ns3/core-module.h"
#include "ns3/network-module.h"
#include "ns3/internet-module.h"
#include "ns3/mobility-module.h"
#include "ns3/lte-module.h"
#include "ns3/wifi-module.h"
#include "ns3/point-to-point-module.h"
#include "ns3/applications-module.h"

using namespace ns3;

int main(int argc, char *argv[])
{
    // =====================================================
    // 1. PARAMETRES GENERAUX
    // =====================================================

    double simulationTime = 45.0;
    double ueSpeed = -0.25;

    uint32_t packetSize = 1024;
    uint32_t packetIntervalUs = 4096;

    // Politique d'offloading
    double udpThresholdMbps = 1.0;

    // Calcul du débit UDP en Mbit/s
    double udpRateMbps =
        (packetSize * 8.0) / packetIntervalUs;

    RngSeedManager::SetSeed(1);
    RngSeedManager::SetRun(1);

    std::cout << "==========================================" << std::endl;
    std::cout << " TP3 - B8 : NETWORK-DRIVEN OFFLOADING" << std::endl;
    std::cout << "==========================================" << std::endl;

    std::cout << "\nPolitique d'offloading :" << std::endl;
    std::cout << "Seuil UDP : " << udpThresholdMbps
              << " Mbit/s" << std::endl;
    std::cout << "Débit UDP calculé : " << udpRateMbps
              << " Mbit/s" << std::endl;

    // =====================================================
    // 2. CREATION DES NOEUDS
    // =====================================================

    NodeContainer ueNodes;
    ueNodes.Create(1);

    NodeContainer enbNodes;
    enbNodes.Create(1);

    NodeContainer wifiApNodes;
    wifiApNodes.Create(1);

    NodeContainer remoteHostNodes;
    remoteHostNodes.Create(1);

    std::cout << "\nNombre de noeuds créés :" << std::endl;
    std::cout << "UE : " << ueNodes.GetN() << std::endl;
    std::cout << "eNodeB : " << enbNodes.GetN() << std::endl;
    std::cout << "Wi-Fi AP : " << wifiApNodes.GetN() << std::endl;
    std::cout << "Remote Host : " << remoteHostNodes.GetN() << std::endl;

    // =====================================================
    // 3. CREATION DU COEUR EPC
    // =====================================================

    Ptr<PointToPointEpcHelper> epcHelper =
        CreateObject<PointToPointEpcHelper>();

    Ptr<LteHelper> lteHelper =
        CreateObject<LteHelper>();

    lteHelper->SetEpcHelper(epcHelper);

    Ptr<Node> pgw = epcHelper->GetPgwNode();

    std::cout << "\nCoeur EPC créé avec succès." << std::endl;
    std::cout << "PGW récupéré." << std::endl;

    // =====================================================
    // 4. LIAISON PGW - REMOTE HOST
    // =====================================================

    Ptr<Node> remoteHost = remoteHostNodes.Get(0);

    InternetStackHelper internet;
    internet.Install(remoteHost);

    PointToPointHelper p2p;

    p2p.SetDeviceAttribute(
        "DataRate", StringValue("100Gbps"));

    p2p.SetDeviceAttribute(
        "Mtu", UintegerValue(1500));

    p2p.SetChannelAttribute(
        "Delay", StringValue("10ms"));

    NetDeviceContainer internetDevices =
        p2p.Install(pgw, remoteHost);

    Ipv4AddressHelper ipv4;

    ipv4.SetBase(
        "1.0.0.0",
        "255.0.0.0");

    Ipv4InterfaceContainer internetInterfaces =
        ipv4.Assign(internetDevices);

    Ipv4Address remoteHostAddress =
        internetInterfaces.GetAddress(1);

    std::cout << "\nConnexion PGW - Remote Host créée." << std::endl;
    std::cout << "Adresse IP Remote Host LTE : "
              << remoteHostAddress << std::endl;

    // =====================================================
    // 5. MOBILITE
    // =====================================================

    // eNodeB : position fixe (0, 0, 30)

    MobilityHelper enbMobility;

    Ptr<ListPositionAllocator> enbPosition =
        CreateObject<ListPositionAllocator>();

    enbPosition->Add(Vector(0.0, 0.0, 30.0));

    enbMobility.SetPositionAllocator(enbPosition);

    enbMobility.SetMobilityModel(
        "ns3::ConstantPositionMobilityModel");

    enbMobility.Install(enbNodes);

    // Wi-Fi AP : position fixe (150, 0, 3)

    MobilityHelper apMobility;

    Ptr<ListPositionAllocator> apPosition =
        CreateObject<ListPositionAllocator>();

    apPosition->Add(Vector(150.0, 0.0, 3.0));

    apMobility.SetPositionAllocator(apPosition);

    apMobility.SetMobilityModel(
        "ns3::ConstantPositionMobilityModel");

    apMobility.Install(wifiApNodes);

    // UE : position initiale (145, 0, 1.5)

    MobilityHelper ueMobility;

    Ptr<ListPositionAllocator> uePosition =
        CreateObject<ListPositionAllocator>();

    uePosition->Add(Vector(145.0, 0.0, 1.5));

    ueMobility.SetPositionAllocator(uePosition);

    ueMobility.SetMobilityModel(
        "ns3::ConstantVelocityMobilityModel");

    ueMobility.Install(ueNodes);

    Ptr<ConstantVelocityMobilityModel> ueMobilityModel =
        ueNodes.Get(0)->GetObject<ConstantVelocityMobilityModel>();

    ueMobilityModel->SetVelocity(
        Vector(ueSpeed, 0.0, 0.0));

    std::cout << "\nMobilité configurée :" << std::endl;
    std::cout << "eNodeB : (0, 0, 30)" << std::endl;
    std::cout << "Wi-Fi AP : (150, 0, 3)" << std::endl;
    std::cout << "UE : (145, 0, 1.5)" << std::endl;
    std::cout << "Vitesse UE : " << ueSpeed << " m/s" << std::endl;

    // =====================================================
    // 6. CONFIGURATION LTE
    // =====================================================

    internet.Install(ueNodes);

    NetDeviceContainer enbLteDevices =
        lteHelper->InstallEnbDevice(enbNodes);

    NetDeviceContainer ueLteDevices =
        lteHelper->InstallUeDevice(ueNodes);

    Ipv4InterfaceContainer ueIpInterfaces =
        epcHelper->AssignUeIpv4Address(ueLteDevices);

    Ipv4StaticRoutingHelper ipv4RoutingHelper;

    Ptr<Ipv4StaticRouting> ueStaticRouting =
        ipv4RoutingHelper.GetStaticRouting(
            ueNodes.Get(0)->GetObject<Ipv4>());

    ueStaticRouting->SetDefaultRoute(
        epcHelper->GetUeDefaultGatewayAddress(),
        1);

    lteHelper->Attach(
        ueLteDevices.Get(0),
        enbLteDevices.Get(0));

    std::cout << "\nRéseau LTE configuré :" << std::endl;
    std::cout << "Adresse IP LTE de l'UE : "
              << ueIpInterfaces.GetAddress(0) << std::endl;
    std::cout << "UE attaché à l'eNodeB." << std::endl;

    // =====================================================
    // 7. CONFIGURATION WI-FI
    // =====================================================

    internet.Install(wifiApNodes);

    YansWifiChannelHelper wifiChannel =
        YansWifiChannelHelper::Default();

    YansWifiPhyHelper wifiPhy;
    wifiPhy.SetChannel(wifiChannel.Create());

    WifiHelper wifi;

    wifi.SetStandard(WIFI_STANDARD_80211n);

    wifi.SetRemoteStationManager(
        "ns3::ConstantRateWifiManager",
        "DataMode", StringValue("HtMcs7"),
        "ControlMode", StringValue("HtMcs0"));

    Ssid ssid = Ssid("TP3-WiFi");

    WifiMacHelper wifiMac;

    // Interface Wi-Fi de l'UE

    wifiMac.SetType(
        "ns3::StaWifiMac",
        "Ssid", SsidValue(ssid),
        "ActiveProbing", BooleanValue(false));

    NetDeviceContainer ueWifiDevices =
        wifi.Install(
            wifiPhy,
            wifiMac,
            ueNodes);

    // Interface Wi-Fi du point d'accès

    wifiMac.SetType(
        "ns3::ApWifiMac",
        "Ssid", SsidValue(ssid));

    NetDeviceContainer apWifiDevices =
        wifi.Install(
            wifiPhy,
            wifiMac,
            wifiApNodes);

    // Attribution des adresses IP

    Ipv4AddressHelper wifiAddress;

    wifiAddress.SetBase(
        "10.1.1.0",
        "255.255.255.0");

    NetDeviceContainer wifiDevices;

    wifiDevices.Add(apWifiDevices);
    wifiDevices.Add(ueWifiDevices);

    Ipv4InterfaceContainer wifiInterfaces =
        wifiAddress.Assign(wifiDevices);

    std::cout << "\nRéseau Wi-Fi configuré :" << std::endl;
    std::cout << "SSID : TP3-WiFi" << std::endl;
    std::cout << "Adresse IP AP : "
              << wifiInterfaces.GetAddress(0) << std::endl;
    std::cout << "Adresse IP Wi-Fi UE : "
              << wifiInterfaces.GetAddress(1) << std::endl;

    // =====================================================
    // 8. CAPTURES PCAP WI-FI
    // =====================================================

    wifiPhy.EnablePcap(
        "tp3/amira/results/pcap/wifi-ue",
        ueWifiDevices.Get(0));

    wifiPhy.EnablePcap(
        "tp3/amira/results/pcap/wifi-ap",
        apWifiDevices.Get(0));

    // =====================================================
    // 9. LIAISON WI-FI AP - REMOTE HOST
    // =====================================================

    PointToPointHelper wifiP2p;

    wifiP2p.SetDeviceAttribute(
        "DataRate", StringValue("100Gbps"));

    wifiP2p.SetDeviceAttribute(
        "Mtu", UintegerValue(1500));

    wifiP2p.SetChannelAttribute(
        "Delay", StringValue("10ms"));

    NetDeviceContainer wifiInternetDevices =
        wifiP2p.Install(
            wifiApNodes.Get(0),
            remoteHost);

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

    // =====================================================
    // 10. ACTIVATION DU TRANSFERT IP SUR L'AP
    // =====================================================

    Ptr<Ipv4> apIpv4 =
        wifiApNodes.Get(0)->GetObject<Ipv4>();

    uint32_t apWifiInterface =
        apIpv4->GetInterfaceForDevice(
            apWifiDevices.Get(0));

    uint32_t apP2pInterface =
        apIpv4->GetInterfaceForDevice(
            wifiInternetDevices.Get(0));

    apIpv4->SetForwarding(
        apWifiInterface, true);

    apIpv4->SetForwarding(
        apP2pInterface, true);

    // =====================================================
    // 11. ROUTES STATIQUES
    // =====================================================

    // Route UE vers le Remote Host côté Wi-Fi

    uint32_t ueWifiInterface =
        ueNodes.Get(0)->GetObject<Ipv4>()
            ->GetInterfaceForDevice(
                ueWifiDevices.Get(0));

    ueStaticRouting->AddHostRouteTo(
        remoteWifiAddress,
        wifiInterfaces.GetAddress(0),
        ueWifiInterface);

    // Route retour du Remote Host vers le réseau Wi-Fi

    Ptr<Ipv4> remoteIpv4 =
        remoteHost->GetObject<Ipv4>();

    Ptr<Ipv4StaticRouting> remoteRouting =
        ipv4RoutingHelper.GetStaticRouting(remoteIpv4);

    uint32_t remoteWifiP2pInterface =
        remoteIpv4->GetInterfaceForDevice(
            wifiInternetDevices.Get(1));

    remoteRouting->AddNetworkRouteTo(
        Ipv4Address("10.1.1.0"),
        Ipv4Mask("255.255.255.0"),
        apInternetAddress,
        remoteWifiP2pInterface);

    // Route retour du Remote Host vers le réseau LTE

    uint32_t remoteLteP2pInterface =
        remoteIpv4->GetInterfaceForDevice(
            internetDevices.Get(1));

    remoteRouting->AddNetworkRouteTo(
        Ipv4Address("7.0.0.0"),
        Ipv4Mask("255.0.0.0"),
        internetInterfaces.GetAddress(0),
        remoteLteP2pInterface);

    std::cout << "\nLiaison Wi-Fi - Remote Host configurée."
              << std::endl;

    std::cout << "Adresse IP AP côté Internet : "
              << apInternetAddress << std::endl;

    std::cout << "Adresse IP Remote Host côté Wi-Fi : "
              << remoteWifiAddress << std::endl;

    // =====================================================
    // 12. APPLICATIONS ET POLITIQUE D'OFFLOADING
    // =====================================================

    uint16_t udpPort = 9000;
    uint16_t tcpPort = 9002;

    // -----------------------------------------------------
    // A. Serveur UDP sur le Remote Host
    // -----------------------------------------------------

    PacketSinkHelper udpSinkHelper(
        "ns3::UdpSocketFactory",
        InetSocketAddress(
            Ipv4Address::GetAny(),
            udpPort));

    ApplicationContainer udpSinkApps =
        udpSinkHelper.Install(remoteHost);

    udpSinkApps.Start(Seconds(0.5));
    udpSinkApps.Stop(Seconds(44.5));

    // -----------------------------------------------------
    // B. Serveur TCP sur le Remote Host
    // -----------------------------------------------------

    PacketSinkHelper tcpSinkHelper(
        "ns3::TcpSocketFactory",
        InetSocketAddress(
            Ipv4Address::GetAny(),
            tcpPort));

    ApplicationContainer tcpSinkApps =
        tcpSinkHelper.Install(remoteHost);

    tcpSinkApps.Start(Seconds(0.5));
    tcpSinkApps.Stop(Seconds(44.5));

    // -----------------------------------------------------
    // C. Décision réseau pour le flux UDP
    // -----------------------------------------------------

    Ipv4Address udpDestination;

    if (udpRateMbps > udpThresholdMbps)
    {
        udpDestination = remoteWifiAddress;

        std::cout << "\nDécision B8 : UDP vers Wi-Fi"
                  << std::endl;
    }
    else
    {
        udpDestination = remoteHostAddress;

        std::cout << "\nDécision B8 : UDP vers LTE"
                  << std::endl;
    }

    // -----------------------------------------------------
    // D. Client UDP
    // -----------------------------------------------------

    UdpClientHelper udpClient(
        udpDestination,
        udpPort);

    udpClient.SetAttribute(
        "MaxPackets",
        UintegerValue(100000));

    udpClient.SetAttribute(
        "Interval",
        TimeValue(MicroSeconds(packetIntervalUs)));

    udpClient.SetAttribute(
        "PacketSize",
        UintegerValue(packetSize));

    ApplicationContainer udpClientApps =
        udpClient.Install(ueNodes.Get(0));

    udpClientApps.Start(Seconds(1.0));
    udpClientApps.Stop(Seconds(44.0));

    // -----------------------------------------------------
    // E. Client TCP : toujours dirigé vers LTE
    // -----------------------------------------------------

    OnOffHelper tcpClient(
        "ns3::TcpSocketFactory",
        InetSocketAddress(remoteHostAddress, tcpPort));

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
        tcpClient.Install(ueNodes.Get(0));

    tcpClientApps.Start(Seconds(1.0));
    tcpClientApps.Stop(Seconds(44.0));

    // =====================================================
    // 13. EXECUTION DE LA SIMULATION
    // =====================================================

    std::cout << "\nDémarrage de la simulation..."
              << std::endl;

    Simulator::Stop(Seconds(simulationTime));

    Simulator::Run();

    // =====================================================
    // 14. RECUPERATION DES RESULTATS
    // =====================================================

    Ptr<PacketSink> udpSink =
        DynamicCast<PacketSink>(
            udpSinkApps.Get(0));

    Ptr<PacketSink> tcpSink =
        DynamicCast<PacketSink>(
            tcpSinkApps.Get(0));

    uint64_t udpRx = udpSink->GetTotalRx();
    uint64_t tcpRx = tcpSink->GetTotalRx();

    std::cout << "\n========== RESULTATS B8 =========="
              << std::endl;

    std::cout << "Débit UDP configuré : "
              << udpRateMbps << " Mbit/s" << std::endl;

    std::cout << "Seuil UDP : "
              << udpThresholdMbps << " Mbit/s" << std::endl;

    std::cout << "UDP reçu : "
              << udpRx << " octets" << std::endl;

    std::cout << "TCP reçu : "
              << tcpRx << " octets" << std::endl;

    std::cout << "Total reçu : "
              << udpRx + tcpRx << " octets" << std::endl;

    std::cout << "Chemin UDP : "
              << (udpRateMbps > udpThresholdMbps
                      ? "Wi-Fi"
                      : "LTE")
              << std::endl;

    std::cout << "Chemin TCP : LTE" << std::endl;

    std::cout << "Durée de simulation : "
              << simulationTime << " secondes" << std::endl;

    std::cout << "Vitesse UE : "
              << ueSpeed << " m/s" << std::endl;

    std::cout << "==================================="
              << std::endl;

    // =====================================================
    // 15. FIN
    // =====================================================

    Simulator::Destroy();

    return 0;
}
