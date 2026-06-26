import { useState } from "react";
import MapView from "./components/MapView";
import Sidebar from "./components/Sidebar";
import InfoPanel from "./components/InfoPanel";

function App() {
  const [seleccionado, setSeleccionado] = useState(null);

  return (
    <div style={{ display: "flex" }}>
      <Sidebar onSelect={setSeleccionado} seleccionado={seleccionado} />
      <div style={{ flex: 1, position: "relative" }}>
        <MapView busSeleccionado={seleccionado} />
        <InfoPanel bus={seleccionado} />
      </div>
    </div>
  );
}

export default App;
