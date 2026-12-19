import { FC } from 'react';

import { CssBaseline } from '@mui/material';
import { blue, blueGrey, green, orange, red } from '@mui/material/colors';
import { createTheme, responsiveFontSizes, ThemeProvider } from '@mui/material/styles';

import { RequiredChildrenProps } from './utils';

const theme = responsiveFontSizes(
  createTheme({
    typography: {
      fontFamily: 'Chakra, Robotto',
    },
    components: {
    MuiCssBaseline: {
      styleOverrides:
      `@font-face {
          font-family: 'Chakra';
          font-style: normal;
          font-display: swap;
          font-weight: 400;
          src: local('Chakra'), local('Chakra-Regular'), url('/fonts/cr.woff2') format('woff2');
          unicodeRange: U+0000-00FF, U+0131, U+0152-0153, U+02BB-02BC, U+02C6, U+02DA, U+02DC, 
                        U+2000-206F, U+2074, U+20AC, U+2122, U+2191, U+2193, U+2212, U+2215, U+FEFF;
        }`,
    },
    MuiOutlinedInput: {
      styleOverrides: {
        input: {
          padding: '12px 12px',
        },
      },
    },
  },
    palette: {
      mode: 'dark',
      background: {
        default: "#000010"
      },
      primary: blue,
      secondary: blueGrey,
      info: {
        main: blue[700],
      },
      warning: {
        main: orange[500]
      },
      error: {
        main: red[500]
      },
      success: {
        main: green[500]
      }
    }
  })
);

const CustomTheme: FC<RequiredChildrenProps> = ({ children }) => (
  <ThemeProvider theme={theme}>
    <CssBaseline />
    {children}
  </ThemeProvider>
);

export default CustomTheme;
