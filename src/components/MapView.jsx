import { useEffect, useState, useRef } from 'react'
import { MapContainer, TileLayer, Marker, Popup, Polyline, useMap } from 'react-leaflet'
import 'leaflet/dist/leaflet.css'
import L from 'leaflet'

const API_KEY = import.meta.env.VITE_ORS_API_KEY

const busIcon = new L.Icon({
  iconUrl: 'https://cdn-icons-png.flaticon.com/512/3448/3448339.png',
  iconSize: [40, 40],
  iconAnchor: [20, 40],
  popupAnchor: [0, -40],
})

const paradas = [
  { id: 1, nombre: 'Paradero Principal', posicion: [-33.0260826, -71.5631777], descripcion: 'Subida — hacen fila aquí' },
  { id: 2, nombre: 'Universidad', posicion: [-33.0712075, -71.5539618], descripcion: 'Destino final' },
  { id: 3, nombre: '1ª Parada bajada', posicion: [-33.0284945, -71.5631441], descripcion: 'Primera parada de vuelta' },
  { id: 4, nombre: '2ª Parada bajada', posicion: [-33.022737, -71.560174], descripcion: 'Segunda parada de vuelta' },
]

async function obtenerRuta(coordenadas) {
  const body = {
    coordinates: coordenadas.map(([lat, lng]) => [lng, lat]),
  }
  const res = await fetch('https://api.openrouteservice.org/v2/directions/driving-car/geojson', {
    method: 'POST',
    headers: {
      'Content-Type': 'application/json',
      'Authorization': API_KEY,
    },
    body: JSON.stringify(body),
  })
  const data = await res.json()
  return data.features[0].geometry.coordinates.map(([lng, lat]) => [lat, lng])
}

function ZoomAlBus({ busSeleccionado }) {
  const map = useMap()
  useEffect(() => {
    if (busSeleccionado) {
      map.flyTo(busSeleccionado.posicion, 16, { duration: 1.2 })
    }
  }, [busSeleccionado, map])
  return null
}

function MapView({ busSeleccionado }) {
  const [rutaIda, setRutaIda] = useState([])
  const [rutaVuelta, setRutaVuelta] = useState([])

  useEffect(() => {
    obtenerRuta([
      [-33.0260826, -71.5631777],
      [-33.026456, -71.562951],
      [-33.026706, -71.562917],
      [-33.027027, -71.562917],
      [-33.0712075, -71.5539618],
    ]).then(setRutaIda)

    obtenerRuta([
      [-33.0712075, -71.5539618],
      [-33.0284945, -71.5631441],
      [-33.022737, -71.560174],
      [-33.0260826, -71.5631777],
    ]).then(setRutaVuelta)
  }, [])

  return (
    <MapContainer
      center={[-33.048, -71.558]}
      zoom={13}
      style={{ height: '100vh', width: '100%' }}
    >
      <TileLayer
        url="https://{s}.tile.openstreetmap.org/{z}/{x}/{y}.png"
        attribution="© OpenStreetMap"
      />

      <ZoomAlBus busSeleccionado={busSeleccionado} />

      {rutaIda.length > 0 && (
        <Polyline positions={rutaIda} color="#1A56DB" weight={4} />
      )}
      {rutaVuelta.length > 0 && (
        <Polyline positions={rutaVuelta} color="#16A34A" weight={4} dashArray="10 6" />
      )}

      {paradas.map((parada) => (
        <Marker key={parada.id} position={parada.posicion} icon={busIcon}>
          <Popup>
            <strong>{parada.nombre}</strong><br />
            {parada.descripcion}
          </Popup>
        </Marker>
      ))}

    </MapContainer>
  )
}

export default MapView