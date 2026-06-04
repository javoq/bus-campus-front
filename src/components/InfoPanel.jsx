function InfoPanel({ bus }) {
  if (!bus) return null

  return (
    <div style={{
      position: 'absolute',
      bottom: '20px',
      left: '50%',
      transform: 'translateX(-50%)',
      background: '#fff',
      borderRadius: '12px',
      padding: '14px 24px',
      display: 'flex',
      gap: '32px',
      boxShadow: '0 4px 20px rgba(0,0,0,0.15)',
      zIndex: 1000,
      fontFamily: 'sans-serif',
      minWidth: '400px',
    }}>
      <div>
        <div style={{ fontSize: '11px', color: '#6b7280' }}>Ruta</div>
        <div style={{ fontSize: '15px', fontWeight: '600' }}>{bus.nombre}</div>
      </div>
      <div>
        <div style={{ fontSize: '11px', color: '#6b7280' }}>Destino</div>
        <div style={{ fontSize: '15px', fontWeight: '600' }}>{bus.destino}</div>
      </div>
      <div>
        <div style={{ fontSize: '11px', color: '#6b7280' }}>ETA</div>
        <div style={{ fontSize: '15px', fontWeight: '600', color: '#1A56DB' }}>{bus.eta}</div>
      </div>
      <div>
        <div style={{ fontSize: '11px', color: '#6b7280' }}>Estado</div>
        <div style={{ fontSize: '15px', fontWeight: '600', color: bus.estado === 'En ruta' ? '#16A34A' : '#D97706' }}>{bus.estado}</div>
      </div>
    </div>
  )
}

export default InfoPanel