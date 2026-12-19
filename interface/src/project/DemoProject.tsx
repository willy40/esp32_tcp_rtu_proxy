
import { FC } from 'react';
import { Navigate, Route, Routes } from 'react-router-dom';

import { Tab } from '@mui/material';

import { RouterTabs, useLayoutTitle, useRouterTab } from '../components';

import BlindsControlForm from './BlindsControlForm';
import LightMqttSettingsForm from './LightMqttSettingsForm';
import LightStateRestForm from './LightStateRestForm';
import LightStateWebSocketForm from './LightStateWebSocketForm';
import Rs232SettingsForm from './Rs232SettingsForm';

const DemoProject: FC = () => {
  useLayoutTitle("Demo Project");
  const { routerTab } = useRouterTab();

  return (
    <>
      <RouterTabs value={routerTab}>
        <Tab value="rs232" label="Rs232 Settings" />
        <Tab value="blinds" label="Żaluzje" />
        <Tab value="rest" label="REST Example" />
        <Tab value="socket" label="WebSocket Example" />
        <Tab value="mqtt" label="MQTT Settings" />
      </RouterTabs>
      <Routes>
        <Route path="rs232" element={<Rs232SettingsForm/>} />
        <Route path="blinds" element={<BlindsControlForm/>} />
        <Route path="rest" element={<LightStateRestForm />} />
        <Route path="mqtt" element={<LightMqttSettingsForm />} />
        <Route path="socket" element={<LightStateWebSocketForm />} />
        <Route path="/*" element={<Navigate replace to="rs232" />} />
      </Routes>
    </>
  );
};

export default DemoProject;
