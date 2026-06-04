const buses = [
  { id: 1, nombre: 'Ruta 1', destino: 'Paradero → Universidad', eta: '4 min', estado: 'En ruta', posicion: [-33.0260826, -71.5631777] },
  { id: 2, nombre: 'Ruta 2', destino: 'Universidad → Paradero', eta: '9 min', estado: 'En ruta', posicion: [-33.0712075, -71.5539618] },
  { id: 3, nombre: 'Ruta 3', destino: 'En espera', eta: '—', estado: 'Parado', posicion: [-33.0260826, -71.5631777] },
]

function Sidebar({ onSelect, seleccionado }) {
  return (
    <div style={{
      width: '260px',
      height: '100vh',
      background: '#fff',
      borderRight: '1px solid #e5e7eb',
      display: 'flex',
      flexDirection: 'column',
      fontFamily: 'sans-serif',
    }}>
      <div style={{ padding: '16px', borderBottom: '1px solid #e5e7eb' }}>
        <h2 style={{ fontSize: '16px', margin: 0 }}>🚌 BusCampus</h2>
        <p style={{ fontSize: '12px', color: '#6b7280', margin: '4px 0 0' }}>Universidad Viña del Mar</p>
      </div>

      {buses.map((bus) => (
        <div
          key={bus.id}
          onClick={() => onSelect(bus)}
          style={{
            padding: '12px 16px',
            borderBottom: '1px solid #e5e7eb',
            cursor: 'pointer',
            background: seleccionado?.id === bus.id ? '#EFF6FF' : '#fff',
            borderLeft: seleccionado?.id === bus.id ? '3px solid #1A56DB' : '3px solid transparent',
          }}
        >
          <div style={{ display: 'flex', justifyContent: 'space-between', marginBottom: '4px' }}>
            <span style={{ fontWeight: '600', fontSize: '13px' }}>{bus.nombre}</span>
            <span style={{
              fontSize: '11px',
              padding: '2px 8px',
              borderRadius: '20px',
              background: bus.estado === 'En ruta' ? '#DCFCE7' : '#FEF9C3',
              color: bus.estado === 'En ruta' ? '#166534' : '#854D0E',
            }}>{bus.estado}</span>
          </div>
          <div style={{ fontSize: '11px', color: '#6b7280', marginBottom: '4px' }}>{bus.destino}</div>
          <div style={{ fontSize: '12px', fontWeight: '500' }}>🕐 Llega en <span style={{ color: '#1A56DB' }}>{bus.eta}</span></div>
        </div>
      ))}
    </div>
  )
}

export default Sidebar