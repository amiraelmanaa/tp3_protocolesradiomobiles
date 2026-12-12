

#include "ns3/core-module.h"
#include "ns3/network-module.h"
#include "ns3/internet-module.h"
#include "ns3/mobility-module.h"
#include "ns3/lte-module.h"
#include "ns3/wifi-module.h"
#include "ns3/point-to-point-module.h"
#include "ns3/applications-module.h"
#include "ns3/flow-monitor-module.h"
#include <map>

using namespace ns3;
double g_lastRssi = -200.0;
double g_lastRssiTime = -100.0;
// Compteurs d'octets reçus, selon l'adresse source du paquet
uint64_t g_bytesLte = 0, g_bytesWifi = 0;
Ipv4Address g_ueWifiAddr;
int g_nbSwitch = 0;
bool g_onWifi = false;

std::map<int, uint64_t> g_lteBins, g_wifiBins;

void RxCallback(Ptr<const Packet> p, const Address &from)
{
    Ipv4Address src = InetSocketAddress::ConvertFrom(from).GetIpv4();
  int s = (int) Simulator::Now().GetSeconds();
  if (src == g_ueWifiAddr) { g_bytesWifi += p->GetSize(); g_wifiBins[s] += p->GetSize(); }
  else                     { g_bytesLte  += p->GetSize(); g_lteBins[s]  += p->GetSize(); }
}
void PrintRssiAndDist(Ptr<Node> ue, Ptr<Node> ap)
{
  double d = ue->GetObject<MobilityModel>()->GetDistanceFrom(ap->GetObject<MobilityModel>());
  std::cout << "RSSIMEAS;" << Simulator::Now().GetSeconds() << ";" << d << ";" << g_lastRssi << std::endl;
  Simulator::Schedule(Seconds(0.5), &PrintRssiAndDist, ue, ap);
}

void SnifferRx(Ptr<const Packet> p, uint16_t channelFreqMhz, WifiTxVector txVector,
               MpduInfo mpdu, SignalNoiseDbm sn, uint16_t staId)
{
  g_lastRssi = sn.signal;
    g_lastRssi = sn.signal;
  g_lastRssiTime = Simulator::Now().GetSeconds();
}
void SetOnlyDefaultRoute(Ptr<Ipv4StaticRouting> routing, Ipv4Address gw, uint32_t iface)
{
  for (int i = (int) routing->GetNRoutes() - 1; i >= 0; i--)
    if (routing->GetRoute(i).IsDefault())
      routing->RemoveRoute(i);
  routing->SetDefaultRoute(gw, iface);
}
void CheckOffloadCondition(Ptr<Node> ue, Ptr<Node> ap, double threshold,
                           Ptr<Ipv4StaticRouting> routing,
                           Ipv4Address wifiGw, uint32_t wifiIf,
                           Ipv4Address lteGw, uint32_t lteIf)
{
  double d = ue->GetObject<MobilityModel>()->GetDistanceFrom(
             ap->GetObject<MobilityModel>());
  double t = Simulator::Now().GetSeconds();


  if (d < threshold && !g_onWifi) {
    SetOnlyDefaultRoute(routing, wifiGw, wifiIf);
    g_onWifi = true; g_nbSwitch++;
    std::cout << "t=" << t << " s : bascule LTE -> WiFi (d=" << d << " m)" << std::endl;
  } else if (d >= threshold && g_onWifi) {
    SetOnlyDefaultRoute(routing, lteGw, lteIf);
    g_onWifi = false; g_nbSwitch++;
    std::cout << "t=" << t << " s : bascule WiFi -> LTE (d=" << d << " m)" << std::endl;
  }
  Simulator::Schedule(Seconds(0.5), &CheckOffloadCondition, ue, ap, threshold,
                      routing, wifiGw, wifiIf, lteGw, lteIf);
  
}
void CheckOffloadRssi(Ptr<Ipv4StaticRouting> routing,
                      Ipv4Address wifiGw, uint32_t wifiIf,
                      Ipv4Address lteGw, uint32_t lteIf,
                      double enterDbm, double exitDbm)
{
  double t = Simulator::Now().GetSeconds();
  // si aucune trame reçue depuis 0,5 s : signal considéré perdu
  double rssi = (t - g_lastRssiTime < 0.5) ? g_lastRssi : -200.0;

  if (!g_onWifi && rssi >= enterDbm) {
    SetOnlyDefaultRoute(routing, wifiGw, wifiIf);
    g_onWifi = true; g_nbSwitch++;
    std::cout << "t=" << t << " s : bascule LTE -> WiFi (RSSI=" << rssi << " dBm)" << std::endl;
  } else if (g_onWifi && rssi < exitDbm) {
    SetOnlyDefaultRoute(routing, lteGw, lteIf);
    g_onWifi = false; g_nbSwitch++;
    std::cout << "t=" << t << " s : bascule WiFi -> LTE (RSSI=" << rssi << " dBm)" << std::endl;
  }
  Simulator::Schedule(Seconds(0.5), &CheckOffloadRssi, routing, wifiGw, wifiIf,
                      lteGw, lteIf, enterDbm, exitDbm);
}
void CheckOffloadHyst(Ptr<Node> ue, Ptr<Node> ap, double enterM, double exitM,
                      Ptr<Ipv4StaticRouting> routing,
                      Ipv4Address wifiGw, uint32_t wifiIf,
                      Ipv4Address lteGw, uint32_t lteIf)
{
  double d = ue->GetObject<MobilityModel>()->GetDistanceFrom(
             ap->GetObject<MobilityModel>());
  double t = Simulator::Now().GetSeconds();
  if (!g_onWifi && d < enterM) {
    SetOnlyDefaultRoute(routing, wifiGw, wifiIf);
    g_onWifi = true; g_nbSwitch++;
    std::cout << "t=" << t << " s : bascule LTE -> WiFi (d=" << d << " m)" << std::endl;
  } else if (g_onWifi && d >= exitM) {
    SetOnlyDefaultRoute(routing, lteGw, lteIf);
    g_onWifi = false; g_nbSwitch++;
    std::cout << "t=" << t << " s : bascule WiFi -> LTE (d=" << d << " m)" << std::endl;
  }
  Simulator::Schedule(Seconds(0.5), &CheckOffloadHyst, ue, ap, enterM, exitM,
                      routing, wifiGw, wifiIf, lteGw, lteIf);
}

int main(int argc, char *argv[])
{
    // =====================================================
    // 1. PARAMETRES GENERAUX
    // =====================================================


    double simulationTime = 45.0;
    double ueSpeed = 5.0;
double radius = 50.0;
std::string mode = "dist";
double enterDbm = -78.7, exitDbm = -81.5;
uint32_t run = 1;
CommandLine cmd(__FILE__);
cmd.AddValue("speed", "vitesse UE (m/s)", ueSpeed);
cmd.AddValue("radius", "rayon de bascule (m)", radius);
cmd.AddValue("run", "numero de run", run);
cmd.AddValue("mode", "dist ou rssi", mode);
cmd.AddValue("enter", "seuil entree (dBm)", enterDbm);
cmd.AddValue("exit", "seuil sortie (dBm)", exitDbm);
cmd.Parse(argc, argv);
RngSeedManager::SetSeed(1);
RngSeedManager::SetRun(run);

    uint32_t packetSize = 1024;
    uint32_t packetIntervalUs = 4096;


    

    std::cout << "==========================================" << std::endl;
    std::cout << " TP3 - LTE / Wi-Fi Offloading" << std::endl;
    std::cout << "==========================================" << std::endl;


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
    std::cout << "Adresse IP Remote Host : "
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


    // UE : position initiale (50, 10, 1.5)
    MobilityHelper ueMobility;


    Ptr<ListPositionAllocator> uePosition =
        CreateObject<ListPositionAllocator>();


    uePosition->Add(Vector(50.0, 10.0, 1.5));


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
    std::cout << "UE : (50, 10, 1.5)" << std::endl;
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


    // Canal Wi-Fi selon le squelette officiel du TP.
    YansWifiChannelHelper wifiChannel =
        YansWifiChannelHelper::Default();


    YansWifiPhyHelper wifiPhy;
    wifiPhy.SetChannel(wifiChannel.Create());


    WifiHelper wifi;


    wifi.SetStandard(WIFI_STANDARD_80211n);


   wifi.SetRemoteStationManager("ns3::IdealWifiManager");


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


   // wifiPhy.EnablePcap(
     //   "tp3/aziza/results/pcap/wifi-ue",
       // ueWifiDevices.Get(0));


    //wifiPhy.EnablePcap(
      //  "tp3/aziza/results/pcap/wifi-ap",
        //apWifiDevices.Get(0));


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
    Config::ConnectWithoutContext(
  "/NodeList/0/DeviceList/*/$ns3::WifiNetDevice/Phy/MonitorSnifferRx",
  MakeCallback(&SnifferRx));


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


   // ===== 12. APPLICATION : UN SEUL FLUX UDP =====
uint16_t port = 9000;
PacketSinkHelper sinkHelper("ns3::UdpSocketFactory",
    InetSocketAddress(Ipv4Address::GetAny(), port));
ApplicationContainer sinkApps = sinkHelper.Install(remoteHost);
sinkApps.Start(Seconds(0.5));
sinkApps.Stop(Seconds(44.5));
g_ueWifiAddr = wifiInterfaces.GetAddress(1);
sinkApps.Get(0)->TraceConnectWithoutContext("Rx", MakeCallback(&RxCallback));


UdpClientHelper client(remoteHostAddress, port);   // toujours 1.0.0.2
client.SetAttribute("MaxPackets", UintegerValue(100000));
client.SetAttribute("Interval", TimeValue(MicroSeconds(packetIntervalUs)));
client.SetAttribute("PacketSize", UintegerValue(packetSize));
ApplicationContainer clientApps = client.Install(ueNodes.Get(0));
clientApps.Start(Seconds(1.0));
clientApps.Stop(Seconds(44.0));


// ===== Route sur l'AP : paquets vers 1.0.0.0/8 -> Remote Host =====
ipv4RoutingHelper.GetStaticRouting(apIpv4)->AddNetworkRouteTo(
    Ipv4Address("1.0.0.0"), Ipv4Mask("255.0.0.0"), remoteWifiAddress, apP2pInterface);


// ===== Lancer la logique de bascule =====
uint32_t lteIf = ueNodes.Get(0)->GetObject<Ipv4>()->GetInterfaceForDevice(ueLteDevices.Get(0));
if (mode == "rssi") {
  Simulator::Schedule(Seconds(0.5), &CheckOffloadRssi, ueStaticRouting,
      wifiInterfaces.GetAddress(0), ueWifiInterface,
      epcHelper->GetUeDefaultGatewayAddress(), lteIf, enterDbm, exitDbm);
} else if (mode == "disthyst") {
  Simulator::Schedule(Seconds(0.5), &CheckOffloadHyst,
      ueNodes.Get(0), wifiApNodes.Get(0), 40.0, 60.0, ueStaticRouting,
      wifiInterfaces.GetAddress(0), ueWifiInterface,
      epcHelper->GetUeDefaultGatewayAddress(), lteIf);
} else {
  Simulator::Schedule(Seconds(0.5), &CheckOffloadCondition,
      ueNodes.Get(0), wifiApNodes.Get(0), radius, ueStaticRouting,
      wifiInterfaces.GetAddress(0), ueWifiInterface,
      epcHelper->GetUeDefaultGatewayAddress(), lteIf);
}

    Ptr<OutputStreamWrapper> rt = Create<OutputStreamWrapper>(&std::cout);
    //Ipv4RoutingHelper::PrintRoutingTableAt(Seconds(29.0), ueNodes.Get(0), rt);
    //Ipv4RoutingHelper::PrintRoutingTableAt(Seconds(31.0), ueNodes.Get(0), rt);





    // =====================================================
    // 13. EXECUTION DE LA SIMULATION
    // =====================================================


    Simulator::Stop(Seconds(simulationTime));
Simulator::Schedule(Seconds(1.0), &PrintRssiAndDist, ueNodes.Get(0), wifiApNodes.Get(0));

    Simulator::Run();


   double total = g_bytesLte + g_bytesWifi;
std::cout << "\n===== RESULTATS =====" << std::endl;
std::cout << "LTE   : " << g_bytesLte  << " octets" << std::endl;
std::cout << "WiFi  : " << g_bytesWifi << " octets" << std::endl;
std::cout << "Nombre de bascules : " << g_nbSwitch << std::endl;
std::cout << "Taux d'offloading  : " << g_bytesWifi / total << std::endl;
std::cout << "\nseconde ; LTE_octets ; WiFi_octets" << std::endl;
for (int s = 0; s <= 45; s++)
  std::cout << s << " ; " << g_lteBins[s] << " ; " << g_wifiBins[s] << std::endl;
  std::cout << "RESULT;" << radius << ";" << ueSpeed << ";" << run << ";"
          << g_bytesLte << ";" << g_bytesWifi << ";"
          << g_bytesWifi / total << ";" << g_nbSwitch << std::endl;



    // =====================================================		
    // 15. FIN
    // =====================================================


    Simulator::Destroy();


    return 0;
}				



