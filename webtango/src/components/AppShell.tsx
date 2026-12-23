import { useEffect } from 'react';
import { Sidebar } from './Sidebar';
import { Header } from './Header';
import { MainContent } from './MainContent';
import { uiStore } from '../stores/UiStore';
import { startIosPolling, stopIosPolling } from '../stores/IosDeviceStore';

import { AndroidStreamModal } from './AndroidStreamModal';
import { IosStreamModal } from './Modal/IosStreamModal';

// React owns the shell, navigation and device views.
export function AppShell() {
  useEffect(() => {
    // Keep the IDE's visibility notification while Sidebar owns active styles.
    const unsubscribe = uiStore.subscribe(() => {
      const tab = uiStore.getState().activeTab;
      window.dispatchEvent(new CustomEvent('automation-ide-visibility', {
        detail: { visible: tab === 'automation_ide' },
      }));
    });

    startIosPolling();

    return () => {
      unsubscribe();
      stopIosPolling();
    };
  }, []);

  return (
    <>
      <div className="app-container">
        <Sidebar />
        <div className="main-wrapper">
          <Header />
          <MainContent />
        </div>
      </div>
      <AndroidStreamModal />
      <IosStreamModal />
    </>
  );
}
