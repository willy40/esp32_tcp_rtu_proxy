import SaveIcon from '@mui/icons-material/Save';
import Box from '@mui/material/Box/Box';
import Button from '@mui/material/Button';
import Grid from '@mui/material/Grid';
import MenuItem from '@mui/material/MenuItem';
import TextField from '@mui/material/TextField';
import { readRs232Settings, updateRs232Settings } from '../api/rs232';
import { ButtonRow, SectionContent } from '../components';
import { Rs232Settings } from '../types';
import { updateValue, useRest } from "../utils";

const gpioPins = [255, 2, 4, 5, 12, 13, 14, 15, 18, 19, 21, 22, 23, 25, 26, 27, 32, 33];

const baudRates = [
  {
    value: 0,
    label: '4800',
  },
  {
    value: 1,
    label: '9600',
  },
  {
    value: 2,
    label: '19200',
  },
  {
    value: 3,
    label: '38400',
  },
  {
    value: 4,
    label: '57600',
  },
  {
    value: 5,
    label: '115200',
  }
];

const Rs232SettingsForm = () => {
  const saveForm = async () => {
    await saveData();
  };

  const {
    loadData, saving, data, setData, saveData, errorMessage
  } = useRest<Rs232Settings>({ read: readRs232Settings, update: updateRs232Settings });

  return (
    <SectionContent title='Rs232 on board chip settings' titleGutter>
      <Box
        component="form"
        sx={{ '& .MuiTextField-root': { m: 1, width: '25ch' } }}
        noValidate
        autoComplete="off"
      >
        <Grid container spacing={2} alignItems="center" sx={{ mt: 1 }}>
          <Grid item xs={12} sm={4}>
            <TextField
              name="chipId"
              label="Device number"
              select
              value={data?.chipId || "0"}
              onChange={updateValue(setData)}
            >
              <MenuItem value="0">UART 0 - GPIO[1, 3]</MenuItem>
              <MenuItem value="1">UART 1 - GPIO[10, 9]</MenuItem>
              <MenuItem value="2">UART 2 - GPIO[17, 16]</MenuItem>
            </TextField>
          </Grid>
          <Grid item xs={12} sm={4}>
            <TextField
              name="enableGpio"
              label="Enable Gpio"
              select
              value={data?.enableGpio || gpioPins[0]}
              onChange={updateValue(setData)}
            >
              {gpioPins.map((x) => {
                return <MenuItem key={x} value={x}>{ x === -1 ? `DISABLED` : `GPIO-${x}`}</MenuItem>;
              })}
            </TextField>
          </Grid>
          <Grid item xs={12} sm={4}>
            <TextField
              name="modbusMode"
              label="Mode"
              select
              value={data?.modbusMode || "0"}
              onChange={updateValue(setData)}
            >
              <MenuItem value="0">TCP</MenuItem>
              <MenuItem value="1">RTU OVER TCP</MenuItem>
            </TextField>
          </Grid>
        </Grid>
        <Grid container spacing={2} alignItems="center" sx={{ mt: 1 }}>
          <Grid item xs={12} sm={4}>
            <TextField
              name="baudRate"
              label="Baud Rate"
              select
              value={data?.baudRate || "0"}
              onChange={updateValue(setData)}
            >
              {baudRates.map((option) => (
                <MenuItem
                  key={option.value}
                  value={option.value}
                >
                  {option.label}
                </MenuItem>
              ))}
            </TextField>
          </Grid>
          <Grid item xs={12} sm={4}>
            <TextField
              name="dataBits"
              label="Data Bits"
              select
              value={data?.dataBits || "3"}
              onChange={updateValue(setData)}
            >
              <MenuItem value="2">7</MenuItem>
              <MenuItem value="3">8</MenuItem>
            </TextField>
          </Grid>
            <Grid item xs={12} sm={4}>
              <TextField
                name="stopBits"
                label="Stop Bits"
                select
                value={data?.stopBits || "1"}
                onChange={updateValue(setData)}
              >
                <MenuItem value="1">1</MenuItem>
                <MenuItem value="3">2</MenuItem>
              </TextField>
            </Grid>
        </Grid>
        <Grid container spacing={2} alignItems="center" sx={{ mt: 1 }}>
          <Grid item xs={12} sm={4}>
            <TextField
              name="parity"
              label="Parity"
              select
              value={data?.parity || "0"}
              onChange={updateValue(setData)}
            >
              <MenuItem value="0">None</MenuItem>
              <MenuItem value="2">Even</MenuItem>
              <MenuItem value="3">Odd</MenuItem>
            </TextField>
          </Grid>
          <Grid item xs={12} sm={4}>
            <TextField
              name="flowControl"
              label="Flow Control"
              select
              value={data?.flowControl || "0"}
              onChange={updateValue(setData)}
            >
              <MenuItem value="0">None</MenuItem>
              <MenuItem value="1">RX (RTS)</MenuItem>
              <MenuItem value="2">TX (CTS)</MenuItem>
              <MenuItem value="3">RX/TX (RTS/CTS)</MenuItem>
              <MenuItem value="4">FULL</MenuItem>
            </TextField>
          </Grid>
        </Grid>
        <ButtonRow mt={1}>
          <Button startIcon={<SaveIcon />} disabled={saving} variant="contained" color="primary" type="submit" onClick={saveForm}>
            Save
          </Button>
        </ButtonRow>
      </Box>
    </SectionContent>
  );
};

export default Rs232SettingsForm;
