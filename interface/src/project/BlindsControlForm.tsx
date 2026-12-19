import {
  Box,
  Grid,
  Typography
} from '@mui/material';

import BlindControl from './blindControl';
import blinds from './blinds';

const BlindsControlForm = () => {
  /*
  useEffect(() => {
    //console.log(blindsData.find((b) => b.direction !== null)?.id);
    return () => {};
  },[blindsData]); //wywołane przy każdej zmianie blindsData

  useEffect(() => {
    console.log("mount");
    return () => {console.log('cleanup mount');};
  }, []);  //wywołane tylko raz przy montowaniu

  useEffect(() => {
    console.log(blindsData.find((b) => b.direction !== null)?.id);
    return () => {console.log('cleanu all');};
  }); //wywołane przy każdej zmianie stanu komponentu
*/

  return (
    <Box sx={{ p: 2 }}>
      <Typography variant="h5" component="h2" textAlign="center" gutterBottom>
        Sterowanie Żaluzjami
      </Typography>

      <Grid container spacing={1}>
        {blinds.map((x) => (
          <BlindControl id={x.id} name={x.name} key={x.id}></BlindControl>
        ))}
      </Grid>
    </Box>
  );
};

export default BlindsControlForm;
