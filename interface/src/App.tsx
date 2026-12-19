import { SnackbarProvider } from 'notistack';
import React, { RefObject } from 'react';

import CloseIcon from '@mui/icons-material/Close';
import { IconButton } from '@mui/material';

import { FeaturesLoader } from './contexts/features';

import AppRouting from './AppRouting';
import CustomTheme from './CustomTheme';

const App = () => {
  const notistackRef: RefObject<any> = React.createRef();

  const onClickDismiss = (key: string | number | undefined) => () => {
    notistackRef.current.closeSnackbar(key);
  };

  return (
    <CustomTheme>
      <SnackbarProvider
        maxSnack={3}
        anchorOrigin={{ vertical: 'bottom', horizontal: 'left' }}
        ref={notistackRef}
        action={(key) => (
          <IconButton onClick={onClickDismiss(key)} size="small">
            <CloseIcon />
          </IconButton>
        )}
      >
        <FeaturesLoader>
          <AppRouting />
        </FeaturesLoader>
      </SnackbarProvider>
    </CustomTheme>
  );
};

export default App;
