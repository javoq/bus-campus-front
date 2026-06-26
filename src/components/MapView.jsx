import { useEffect, useState } from "react";
import { MapContainer, TileLayer, Marker, Popup, useMap } from "react-leaflet";
import "leaflet/dist/leaflet.css";
import L from "leaflet";

// Ícono para los paraderos (puntos fijos)
const paraderoIcon = new L.Icon({
  iconUrl: "https://cdn-icons-png.flaticon.com/512/447/447031.png",
  iconSize: [28, 28],
  iconAnchor: [14, 28],
  popupAnchor: [0, -28],
});

// Ícono para el bus en vivo (lo que reporta el GPS)
const busIcon = new L.Icon({
  iconUrl: "https://cdn-icons-png.flaticon.com/512/3448/3448339.png",
  iconSize: [40, 40],
  iconAnchor: [20, 40],
  popupAnchor: [0, -40],
});

const paradas = [
  {
    id: 1,
    nombre: "Paradero Principal",
    posicion: [-33.0260826, -71.5631777],
    descripcion: "Subida — hacen fila aquí",
  },
  {
    id: 2,
    nombre: "Universidad",
    posicion: [-33.0712075, -71.5539618],
    descripcion: "Destino final",
  },
  {
    id: 3,
    nombre: "1ª Parada bajada",
    posicion: [-33.0284945, -71.5631441],
    descripcion: "Primera parada de vuelta",
  },
  {
    id: 4,
    nombre: "2ª Parada bajada",
    posicion: [-33.022737, -71.560174],
    descripcion: "Segunda parada de vuelta",
  },
];

// Distancia en metros entre dos coordenadas (fórmula de Haversine)
function distanciaMetros([lat1, lng1], [lat2, lng2]) {
  const R = 6371000;
  const rad = Math.PI / 180;
  const dLat = (lat2 - lat1) * rad;
  const dLng = (lng2 - lng1) * rad;
  const a =
    Math.sin(dLat / 2) ** 2 +
    Math.cos(lat1 * rad) * Math.cos(lat2 * rad) * Math.sin(dLng / 2) ** 2;
  return R * 2 * Math.atan2(Math.sqrt(a), Math.sqrt(1 - a));
}

// ETA aproximado: distancia recta al destino / velocidad promedio
function etaAproximado(posBus, posDestino, velKmh = 25) {
  const metros = distanciaMetros(posBus, posDestino);
  const minutos = (metros / 1000 / velKmh) * 60;
  if (minutos < 1) return "Llegando";
  return `${Math.round(minutos)} min`;
}

function ZoomAlBus({ busSeleccionado }) {
  const map = useMap();
  useEffect(() => {
    if (busSeleccionado) {
      map.flyTo(busSeleccionado.posicion, 16, { duration: 1.2 });
    }
  }, [busSeleccionado, map]);
  return null;
}

function MapView({ busSeleccionado }) {
  // Posición en vivo del bus. Arranca con la del bus seleccionado.
  const [posBus, setPosBus] = useState(busSeleccionado?.posicion ?? null);

  // Cuando cambias de bus en el sidebar, reseteamos la posición
  useEffect(() => {
    setPosBus(busSeleccionado?.posicion ?? null);
  }, [busSeleccionado]);

  // 🔌 AQUÍ se conecta el GPS real.
  // Reemplaza este intervalo de ejemplo por tu fuente de datos:
  // - fetch a tu backend, o
  // - un WebSocket que reciba lat/lng del dispositivo en el bus.
  useEffect(() => {
    if (!busSeleccionado) return;

    const intervalo = setInterval(async () => {
      // EJEMPLO con fetch a un backend tuyo:
      // const res = await fetch(`/api/bus/${busSeleccionado.id}/posicion`)
      // const data = await res.json()  // { lat, lng }
      // setPosBus([data.lat, data.lng])

      // Mientras no tengas backend, dejamos la posición fija:
      setPosBus(busSeleccionado.posicion);
    }, 5000); // cada 5 segundos

    return () => clearInterval(intervalo);
  }, [busSeleccionado]);

  const destino = [-33.0712075, -71.5539618]; // Universidad
  const eta = posBus ? etaAproximado(posBus, destino) : "—";

  return (
    <MapContainer
      center={[-33.048, -71.558]}
      zoom={13}
      style={{ height: "100vh", width: "100%" }}
    >
      <TileLayer
        url="https://{s}.tile.openstreetmap.org/{z}/{x}/{y}.png"
        attribution="© OpenStreetMap"
      />

      <ZoomAlBus busSeleccionado={busSeleccionado} />

      {/* Paraderos fijos */}
      {paradas.map((parada) => (
        <Marker key={parada.id} position={parada.posicion} icon={paraderoIcon}>
          <Popup>
            <strong>{parada.nombre}</strong>
            <br />
            {parada.descripcion}
          </Popup>
        </Marker>
      ))}

      {/* Bus en vivo */}
      {posBus && (
        <Marker position={posBus} icon={busIcon}>
          <Popup>
            <strong>{busSeleccionado?.nombre ?? "Bus"}</strong>
            <br />
            ETA a la Universidad: {eta}
          </Popup>
        </Marker>
      )}
    </MapContainer>
  );
}

export default MapView;
